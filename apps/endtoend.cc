/*
 * endtoend.cc - 端到端网络通信演示程序
 *
 * 这个文件实现了一个完整的端到端网络通信系统，演示了：
 * 1. TCP协议栈的使用
 * 2. 网络接口的模拟
 * 3. 路由器功能的实现
 * 4. 客户端-服务器通信模式
 *
 * 系统架构：
 * [主机] <---> [路由器] <---> [互联网] <---> [路由器] <---> [主机]
 *                                  ↑
 *                              UDP隧道连接
 */

#include "address.hh"                  // IP地址和端口管理
#include "arp_message.hh"             // ARP协议消息处理
#include "bidirectional_stream_copy.hh" // 双向数据流复制
#include "exception.hh"               // 异常处理
#include "helpers.hh"                 // 辅助函数
#include "router.hh"                  // 路由器实现
#include "tcp_minnow_socket_impl.hh"  // TCP套接字实现
#include "tcp_over_ip.hh"             // TCP over IP协议

#include <cstdlib>
#include <iostream>
#include <thread>
#include <utility>

using namespace std;

/**
 * 生成随机的主机以太网地址
 *
 * 以太网地址格式：6字节(48位)，例如：02:XX:XX:XX:XX:XX
 * 第一个字节的最低2位用于标识地址类型：
 * - bit 0 (LSB): 0=单播，1=多播
 * - bit 1: 0=全球唯一，1=本地管理
 *
 * @return 生成的私有以太网地址（本地管理的单播地址）
 */
EthernetAddress random_host_ethernet_address()
{
  EthernetAddress addr;
  // 为地址的每个字节生成随机值
  for ( auto& byte : addr ) {
    byte = random_device()(); // 使用随机本地以太网地址
  }
  addr.at( 0 ) |= 0x02; // 设置bit 1为1，标记为私有（本地管理）地址
  addr.at( 0 ) &= 0xfe; // 设置bit 0为0，标记为单播地址

  return addr;
}

/**
 * 生成随机的路由器以太网地址
 *
 * 路由器地址使用特定的格式：02:00:00:XX:XX:XX
 * 前三个字节固定，后三个字节随机，便于识别和调试
 *
 * @return 生成的路由器以太网地址
 */
EthernetAddress random_router_ethernet_address()
{
  EthernetAddress addr;
  // 为地址的每个字节生成随机值
  for ( auto& byte : addr ) {
    byte = random_device()(); // 使用随机本地以太网地址
  }
  addr.at( 0 ) = 0x02; // 固定第一个字节，标记为私有地址
  addr.at( 1 ) = 0;    // 固定第二个字节为0
  addr.at( 2 ) = 0;    // 固定第三个字节为0，形成路由器地址模式

  return addr;
}

/**
 * 尝试从文件描述符接收以太网帧
 *
 * 网络帧的层次结构：
 * [以太网头] + [IP头] + [TCP头] + [数据载荷]
 *
 * @param fd 文件描述符，用于读取网络数据
 * @return 成功时返回解析的以太网帧，失败时返回空值
 */
optional<EthernetFrame> maybe_receive_frame( FileDescriptor& fd )
{
  // 预分配字符串向量来存储各层协议头部
  vector<string> strs( 4 );
  strs.at( 0 ).resize( EthernetHeader::LENGTH );    // 以太网头部（14字节）
  strs.at( 1 ).resize( IPv4Header::LENGTH );       // IPv4头部（20字节）
  strs.at( 2 ).resize( TCPSegment::HEADER_LENGTH ); // TCP头部（20字节）
  // strs[3] 用于存储TCP载荷数据（可变长度）

  // 从文件描述符读取数据到预分配的缓冲区
  fd.read( strs );

  // 尝试解析接收到的数据为以太网帧
  EthernetFrame frame;
  if ( not parse( frame, move( strs ) ) ) {
    return {}; // 解析失败，返回空值
  }

  return frame; // 解析成功，返回以太网帧
}

/**
 * 创建一对相互连接的套接字
 *
 * 使用Unix域套接字创建本地进程间通信管道，用于模拟网络接口之间的连接
 * AF_UNIX: Unix域套接字（本地通信）
 * SOCK_DGRAM: 数据报套接字（类似UDP，保持消息边界）
 *
 * @return 返回一对相互连接的文件描述符
 */
inline pair<FileDescriptor, FileDescriptor> make_socket_pair()
{
  array<int, 2> fds {}; // 存储套接字对的文件描述符

  // 创建套接字对，失败时抛出异常
  CheckSystemCall( "socketpair", ::socketpair( AF_UNIX, SOCK_DGRAM, 0, fds.data() ) );

  // 将原始文件描述符包装为RAII管理的FileDescriptor对象
  return { FileDescriptor { fds[0] }, FileDescriptor { fds[1] } };
}

/**
 * 网络接口适配器类
 *
 * 这个类将NetworkInterface适配为TCPOverIPv4Adapter，提供TCP over IP的功能
 * 它模拟了一个网络接口卡(NIC)，处理以太网帧的发送和接收
 */
class NetworkInterfaceAdapter : public TCPOverIPv4Adapter
{
private:
  /**
   * 发送器类 - 实现网络接口的输出端口
   *
   * 当NetworkInterface需要发送以太网帧时，会调用这个类的transmit方法
   */
  struct Sender : public NetworkInterface::OutputPort
  {
    // 创建套接字对用于模拟网络链路
    pair<FileDescriptor, FileDescriptor> sockets { make_socket_pair() };

    /**
     * 传输以太网帧
     * @param n 网络接口引用（未使用）
     * @param x 要发送的以太网帧
     */
    void transmit( const NetworkInterface& n [[maybe_unused]], const EthernetFrame& x ) override
    {
      // 序列化以太网帧并写入套接字
      sockets.first.write( serialize( x ) );
    }
  };

  // 发送器实例，用于处理出站以太网帧
  shared_ptr<Sender> sender_ = make_shared<Sender>();

  // 网络接口实例，处理ARP、IP等网络层功能
  NetworkInterface _interface;

  // 下一跳地址（默认网关）
  Address _next_hop;

public:
  /**
   * 构造函数
   * @param ip_address 本地IP地址
   * @param next_hop 下一跳地址（通常是网关）
   */
  NetworkInterfaceAdapter( const Address& ip_address, const Address& next_hop ) // NOLINT(*-swappable-*)
    : _interface( "network interface adapter", sender_, random_host_ethernet_address(), ip_address )
    , _next_hop( next_hop )
  {}

  /**
   * 读取TCP消息
   * 从网络接口读取以太网帧，解析出IP数据报，再提取TCP消息
   *
   * @return 解析出的TCP消息，或空值
   */
  optional<TCPMessage> read()
  {
    // 尝试从套接字读取以太网帧
    auto frame_opt = maybe_receive_frame( sender_->sockets.first );
    if ( not frame_opt ) {
      return {};
    }

    // 将以太网帧交给网络接口处理，获取IP数据报
    _interface.recv_frame( move( frame_opt.value() ) );

    // 尝试将IPv4数据报解析为TCP
    if ( _interface.datagrams_received().empty() ) {
      return {}; // 没有数据报或解析失败
    }

    // 获取第一个IP数据报并提取TCP消息
    InternetDatagram dgram = move( _interface.datagrams_received().front() );
    _interface.datagrams_received().pop();
    return unwrap_tcp_in_ip( move( dgram ) ); // 从 IP 数据报中提取 TCP 消息
  }

  /**
   * 写入TCP消息
   * 将TCP消息封装为IP数据报，再通过网络接口发送
   *
   * @param msg 要发送的TCP消息
   */
  void write( const TCPMessage& msg ) {
    _interface.send_datagram( wrap_tcp_in_ip( msg ), _next_hop );
  }

  /**
   * 时间滴答函数
   * 用于处理定时任务，如ARP表过期清理
   *
   * @param ms_since_last_tick 距离上次调用的时间（毫秒）
   */
  void tick( const size_t ms_since_last_tick ) {
    _interface.tick( ms_since_last_tick );
  }

  /**
   * 获取网络接口引用
   * @return 网络接口对象的引用
   */
  NetworkInterface& interface() { return _interface; }

  /**
   * 获取数据传输的文件描述符
   * @return 用于数据传输的文件描述符
   */
  FileDescriptor& fd() { return sender_->sockets.first; }

  /**
   * 获取以太网帧传输的文件描述符
   * @return 用于以太网帧传输的文件描述符
   */
  FileDescriptor& frame_fd() { return sender_->sockets.second; }
};

/**
 * TCP端到端套接字类
 *
 * 这个类封装了TCP套接字的端到端功能，使用NetworkInterfaceAdapter
 * 作为底层网络适配器，提供完整的TCP/IP通信能力
 */
class TCPSocketEndToEnd : public TCPMinnowSocket<NetworkInterfaceAdapter>
{
  Address _local_address; // 本地地址（IP + 端口）

public:
  /**
   * 构造函数
   * @param ip_address 本地IP地址
   * @param next_hop 下一跳地址（网关）
   */
  TCPSocketEndToEnd( const Address& ip_address, const Address& next_hop )
    : TCPMinnowSocket<NetworkInterfaceAdapter>( NetworkInterfaceAdapter( ip_address, next_hop ) )
    , _local_address( ip_address )
  {}

  /**
   * 连接到远程主机（客户端模式）
   *
   * 随机选择一个本地端口，并向指定的远程地址发起TCP连接
   *
   * @param address 远程主机的地址（IP + 端口）
   */
  void connect( const Address& address )
  {
    FdAdapterConfig multiplexer_config;

    // 为本地地址随机分配一个端口
    _local_address = Address { _local_address.ip(), static_cast<uint16_t>( random_device()() ) };
    cerr << "DEBUG: Connecting from " << _local_address.to_string() << "...\n";

    // 配置连接参数
    multiplexer_config.source = _local_address;      // 源地址
    multiplexer_config.destination = address;        // 目标地址

    // 发起TCP连接
    TCPMinnowSocket<NetworkInterfaceAdapter>::connect( {}, multiplexer_config );
  }

  /**
   * 绑定到指定地址（服务器模式准备）
   *
   * @param address 要绑定的地址
   */
  void bind( const Address& address )
  {
    // 检查IP地址是否匹配
    if ( address.ip() != _local_address.ip() ) {
      throw runtime_error( "Cannot bind to " + address.to_string() );
    }
    // 更新本地地址的端口
    _local_address = Address { _local_address.ip(), address.port() };
  }

  /**
   * 监听并接受连接（服务器模式）
   *
   * 在绑定的地址上监听入站TCP连接请求
   */
  void listen_and_accept()
  {
    FdAdapterConfig multiplexer_config;
    multiplexer_config.source = _local_address; // 设置监听地址
    TCPMinnowSocket<NetworkInterfaceAdapter>::listen_and_accept( {}, multiplexer_config );
  }

  /**
   * 获取网络适配器引用
   * @return 网络接口适配器的引用
   */
  NetworkInterfaceAdapter& adapter() { return _datagram_adapter; }
};

// NOLINTBEGIN(*-cognitive-complexity)
/**
 * 主程序体 - 实现端到端网络通信
 *
 * 这个函数实现了一个完整的网络系统，包括：
 * 1. 创建模拟的网络环境（主机、路由器、互联网）
 * 2. 设置路由表和网络接口
 * 3. 实现客户端-服务器通信
 * 4. 处理事件循环和数据转发
 *
 * @param is_client 是否为客户端模式
 * @param bounce_host 跳板服务器主机名
 * @param bounce_port 跳板服务器端口
 * @param debug 是否开启调试模式
 */
void program_body( bool is_client, const string& bounce_host, const string& bounce_port, const bool debug )
{
  /**
   * 输出帧缓冲区类
   *
   * 实现网络接口的输出端口，将要发送的以太网帧
   * 存储在队列中，等待处理
   */
  class FramesOut : public NetworkInterface::OutputPort
  {
  public:
    queue<EthernetFrame> frames {}; // 以太网帧队列

    /**
     * 传输以太网帧
     * @param n 网络接口引用（未使用）
     * @param x 要发送的以太网帧
     */
    void transmit( const NetworkInterface& n [[maybe_unused]], const EthernetFrame& x ) override
    {
      frames.push( clone( x ) ); // 复制帧并加入队列
    }
  };

  // 创建输出缓冲区：路由器到主机的数据流
  auto router_to_host = make_shared<FramesOut>();
  // 创建输出缓冲区：路由器到互联网的数据流
  auto router_to_internet = make_shared<FramesOut>();

  // 创建UDP套接字用于互联网通信
  UDPSocket internet_socket;
  const Address bounce_address { bounce_host, bounce_port };

  /* 通知跳板服务器我们的位置 */
  // 发送多个空消息确保连接建立（UDP不可靠）
  internet_socket.sendto( bounce_address, "" );
  internet_socket.sendto( bounce_address, "" );
  internet_socket.sendto( bounce_address, "" );
  // 建立与跳板服务器的连接
  internet_socket.connect( bounce_address );

  /* 设置路由器 */
  Router router; // 创建路由器实例

  // 网络接口ID
  unsigned int host_side {};     // 主机侧接口ID
  unsigned int internet_side {}; // 互联网侧接口ID

  /* 根据客户端/服务器模式配置不同的网络拓扑 */
  if ( is_client ) {
    // 客户端配置：192.168.0.x 网段

    // 添加主机侧网络接口（连接客户端主机）
    host_side = router.add_interface( make_shared<NetworkInterface>(
      "host_side", router_to_host, random_router_ethernet_address(), Address { "192.168.0.1" } ) );

    // 添加互联网侧网络接口（连接到公网）
    internet_side = router.add_interface( make_shared<NetworkInterface>(
      "internet side", router_to_internet, random_router_ethernet_address(), Address { "10.0.0.192" } ) );

    // 配置路由表
    router.add_route( Address { "192.168.0.0" }.ipv4_numeric(), 16, {}, host_side );        // 本地网段路由
    router.add_route( Address { "10.0.0.0" }.ipv4_numeric(), 8, {}, internet_side );       // 公网路由
    router.add_route( Address { "172.16.0.0" }.ipv4_numeric(), 12, Address { "10.0.0.172" }, internet_side ); // 到服务器的路由
  } else {
    // 服务器配置：172.16.0.x 网段

    // 添加主机侧网络接口（连接服务器主机）
    host_side = router.add_interface( make_shared<NetworkInterface>(
      "host_side", router_to_host, random_router_ethernet_address(), Address { "172.16.0.1" } ) );

    // 添加互联网侧网络接口（连接到公网）
    internet_side = router.add_interface( make_shared<NetworkInterface>(
      "internet side", router_to_internet, random_router_ethernet_address(), Address { "10.0.0.172" } ) );

    // 配置路由表
    router.add_route( Address { "172.16.0.0" }.ipv4_numeric(), 12, {}, host_side );        // 本地网段路由
    router.add_route( Address { "10.0.0.0" }.ipv4_numeric(), 8, {}, internet_side );      // 公网路由
    router.add_route( Address { "192.168.0.0" }.ipv4_numeric(), 16, Address { "10.0.0.192" }, internet_side ); // 到客户端的路由
  }

  /* 创建 TCP 套接字 */
  // 根据客户端/服务器模式使用不同的IP地址和网关
  TCPSocketEndToEnd sock = is_client ?
    TCPSocketEndToEnd { Address { "192.168.0.50" }, Address { "192.168.0.1" } }    // 客户端：192.168.0.50 -> 网关 192.168.0.1
    : TCPSocketEndToEnd { Address { "172.16.0.100" }, Address { "172.16.0.1" } };  // 服务器：172.16.0.100 -> 网关 172.16.0.1

  // 线程退出标志
  atomic<bool> exit_flag {};

  /* 设置网络处理线程 */
  // 这个线程负责处理网络事件和数据转发
  thread network_thread( [&]() {
    try {
      EventLoop event_loop; // 创建事件循环

      /* 添加事件处理规则 */

      // 规分1：处理从主机到路由器的以太网帧
      // 当主机发送数据时，这个规则会被触发
      event_loop.add_rule( "frames from host to router", sock.adapter().frame_fd(), Direction::In, [&] {
        // 读取从主机发来的以太网帧
        auto frame_opt = maybe_receive_frame( sock.adapter().frame_fd() );
        if ( not frame_opt ) {
          return; // 没有数据可读
        }
        EthernetFrame frame = move( frame_opt.value() );

        // 调试信息：显示从主机到路由器的数据流
        if ( debug ) {
          cerr << "     Host->router:     " << summary( frame ) << "\n";
        }

        // 将以太网帧交给路由器的主机侧接口处理
        router.interface( host_side )->recv_frame( move( frame ) );
        // 触发路由决策，将数据转发到正确的接口
        router.route();
      } );

      // 规分2：处理从路由器到主机的以太网帧
      // 当路由器有数据要发送给主机时，这个规则会被触发
      event_loop.add_rule(
        "frames from router to host",
        sock.adapter().frame_fd(),        // 监听的文件描述符
        Direction::Out,                   // 可写时触发
        [&] {
          auto& f = router_to_host;       // 获取输出缓冲区

          // 调试信息：显示从路由器到主机的数据流
          if ( debug ) {
            cerr << "     Router->host:     " << summary( f->frames.front() ) << "\n";
          }

          // 将以太网帧发送给主机
          sock.adapter().frame_fd().write( serialize( f->frames.front() ) );
          f->frames.pop(); // 从队列中移除已发送的帧
        },
        [&] { return not router_to_host->frames.empty(); } ); // 仅在有数据时触发

      // 规分3：处理从路由器到互联网的以太网帧
      // 当路由器有数据要发送到互联网时，这个规则会被触发
      event_loop.add_rule(
        "frames from router to Internet",
        internet_socket,                  // 监听UDP套接字
        Direction::Out,                   // 可写时触发
        [&] {
          auto& f = router_to_internet;   // 获取输出缓冲区

          // 调试信息：显示从路由器到互联网的数据流
          if ( debug ) {
            cerr << "     Router->Internet: " << summary( f->frames.front() ) << "\n";
          }

          // 通过UDP套接字发送到互联网
          internet_socket.write( serialize( f->frames.front() ) );
          f->frames.pop(); // 从队列中移除已发送的帧
        },
        [&] { return not router_to_internet->frames.empty(); } ); // 仅在有数据时触发

      // 规分4：处理从互联网到路由器的以太网帧
      // 当从互联网收到数据时，这个规则会被触发
      event_loop.add_rule( "frames from Internet to router", internet_socket, Direction::In, [&] {
        // 从UDP套接字读取以太网帧
        auto frame_opt = maybe_receive_frame( internet_socket );
        if ( not frame_opt ) {
          return; // 没有数据可读
        }
        EthernetFrame frame = move( frame_opt.value() );

        // 调试信息：显示从互联网到路由器的数据流
        if ( debug ) {
          cerr << "     Internet->router: " << summary( frame ) << "\n";
        }

        // 将以太网帧交给路由器的互联网侧接口处理
        router.interface( internet_side )->recv_frame( move( frame ) );
        // 触发路由决策，将数据转发到正确的接口
        router.route();
      } );

      /* 主事件循环 */
      while ( true ) {
        // 等待事件发生，最长等待10毫秒
        if ( EventLoop::Result::Exit == event_loop.wait_next_event( 10 ) ) {
          cerr << "Exiting...\n";
          return; // 所有事件规则都被取消，退出循环
        }

        // 定时处理：让路由器的两个接口执行定时任务
        // 例如ARP表过期清理、超时重传等
        router.interface( host_side )->tick( 10 );     // 主机侧接口的定时处理
        router.interface( internet_side )->tick( 10 ); // 互联网侧接口的定时处理

        // 检查退出标志
        if ( exit_flag ) {
          return;
        }
      }
    } catch ( const exception& e ) {
      cerr << "Thread ending from exception: " << e.what() << "\n";
    }
  } ); // 网络线程结束

  /* 主线程：处理TCP连接和数据传输 */
  try {
    if ( is_client ) {
      // 客户端模式：连接到服务器
      sock.connect( Address { "172.16.0.100", 1234 } ); // 连接到 172.16.0.100:1234
    } else {
      // 服务器模式：绑定地址并监听连接
      sock.bind( Address { "172.16.0.100", 1234 } );   // 绑定到 172.16.0.100:1234
      sock.listen_and_accept();                         // 监听并接受连接
    }

    // 开始双向数据传输（将标准输入/输出与TCP套接字连接）
    bidirectional_stream_copy( sock, "172.16.0.100" );

    // 等待TCP连接关闭
    sock.wait_until_closed();
  } catch ( const exception& e ) {
    cerr << "Exception: " << e.what() << "\n";
  }

  /* 清理工作 */
  cerr << "Exiting... ";
  exit_flag = true;        // 设置退出标志，通知网络线程退出
  network_thread.join();   // 等待网络线程结束
  cerr << "done.\n";
}
// NOLINTEND(*-cognitive-complexity)

/**
 * 打印程序使用方法
 *
 * @param argv0 程序名称
 */
void print_usage( const string& argv0 )
{
  cerr << "Usage: " << argv0 << " client HOST PORT [debug]\n";
  cerr << "or     " << argv0 << " server HOST PORT [debug]\n";
}

/**
 * 主函数 - 程序入口点
 *
 * 这个程序演示了一个完整的端到端网络通信系统。
 * 它可以作为客户端或服务器运行，通过模拟的网络环境
 * 实现TCP连接和数据传输。
 *
 * 命令行参数：
 * - 第1个参数: "client" 或 "server" （运行模式）
 * - 第2个参数: 跳板服务器主机名
 * - 第3个参数: 跳板服务器端口
 * - 第4个参数（可选）: "debug" 标志
 */
int main( int argc, char* argv[] )
{
  try {
    // 防御性编程：检查参数数量
    if ( argc <= 0 ) {
      abort(); // 严格检查：如果argc <= 0，不要访问argv[0]
    }

    auto args = span( argv, argc ); // 创建参数数组的span视图

    // 重复检查（原代码的况余）
    if ( argc <= 0 ) {
      abort(); // 严格检查：如果argc <= 0，不要访问argv[0]
    }

    // 检查参数数量：必须是4个或5个参数
    if ( argc != 4 and argc != 5 ) {
      print_usage( args[0] );
      return EXIT_FAILURE;
    }

    // 检查运行模式参数
    if ( args[1] != "client"s and args[1] != "server"s ) {
      print_usage( args[0] );
      return EXIT_FAILURE;
    }

    // 调用主程序体
    program_body(
      args[1] == "client"s,  // 是否为客户端模式
      args[2],               // 跳板服务器主机名
      args[3],               // 跳板服务器端口
      argc == 5              // 是否开启调试模式
    );
  } catch ( const exception& e ) {
    cerr << e.what() << "\n";
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
