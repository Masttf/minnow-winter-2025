/*
 * tcp_minnow_socket_impl.hh - TCP Minnow 套接字实现
 *
 * 这个文件包含了 TCPMinnowSocket 模板类的完整实现，它是 Minnow 项目中
 * TCP 套接字的核心实现。主要功能包括：
 *
 * 1. TCP 连接的建立和管理（客户端连接、服务器监听）
 * 2. 事件驱动的网络 I/O 处理
 * 3. 多线程 TCP 处理（主线程 + TCP 工作线程）
 * 4. 应用数据与网络数据之间的双向转换
 * 5. TCP 协议状态管理和错误处理
 *
 * 核心设计模式：
 * - 模板设计：支持不同的数据报适配器（UDP、IP、以太网等）
 * - 事件驱动：使用 EventLoop 处理异步 I/O
 * - 生产者-消费者：通过 Unix 域套接字在线程间传递数据
 */

#include "tcp_minnow_socket.hh"

#include "exception.hh"

#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/socket.h>
#include <utility>

// TCP 定时器间隔：每 10 毫秒执行一次 tick 操作
// 用于处理 TCP 超时重传、拥塞控制等定时任务
static constexpr size_t TCP_TICK_MS = 10;

/**
 * 获取当前时间戳（毫秒）
 *
 * 使用 steady_clock 确保时间的单调递增，不受系统时间调整影响
 * 主要用于 TCP 定时器和性能测量
 *
 * @return 当前时间戳（毫秒）
 */
inline uint64_t timestamp_ms()
{
  // 编译时检查：确保 steady_clock 的精度是纳秒
  static_assert( std::is_same_v<std::chrono::steady_clock::duration, std::chrono::nanoseconds> );

  // 获取纳秒时间戳并转换为毫秒
  return std::chrono::steady_clock::now().time_since_epoch().count() / 1000000;
}

/**
 * TCP 事件循环 - TCP 套接字的核心运行循环
 *
 * 这个函数实现了 TCP 连接的主要运行逻辑：
 * 1. 等待和处理网络事件（数据接收、发送等）
 * 2. 执行 TCP 协议的定时任务（超时重传、拥塞控制等）
 * 3. 管理 TCP 连接的生命周期
 *
 * @param condition 循环继续条件的函数对象，返回 true 时继续循环
 */
template<TCPDatagramAdapter AdaptT>
void TCPMinnowSocket<AdaptT>::_tcp_loop( const std::function<bool()>& condition )
{
  auto base_time = timestamp_ms(); // 记录循环开始时间

  while ( condition() ) {
    // 等待事件发生，最多等待 TCP_TICK_MS 毫秒
    auto ret = _eventloop.wait_next_event( TCP_TICK_MS );

    // 检查退出条件
    if ( ret == EventLoop::Result::Exit or _abort ) {
      break; // 事件循环要求退出或收到中止信号
    }

    // 确保 TCP 连接已初始化
    if ( not _tcp.has_value() ) {
      throw std::runtime_error( "_tcp_loop entered before TCPPeer initialized" );
    }

    // 如果 TCP 连接处于活动状态，执行定时任务
    if ( _tcp.value().active() ) {
      const auto next_time = timestamp_ms();
      const auto elapsed = next_time - base_time; // 计算时间间隔

      // 执行 TCP 协议的定时任务（重传、拥塞控制等）
      _tcp.value().tick( elapsed, [&]( auto x ) { _datagram_adapter.write( x ); } );

      // 执行数据报适配器的定时任务
      _datagram_adapter.tick( elapsed );

      base_time = next_time; // 更新基准时间
    }
  }
}

/**
 * TCPMinnowSocket 构造函数
 *
 * 创建一个 TCP 套接字，使用提供的 Unix 域套接字对进行线程间通信
 * 和指定的数据报适配器处理底层网络传输。
 *
 * 线程间通信架构：
 * [应用线程] <--Unix域套接字--> [TCP工作线程] <--适配器--> [网络]
 *
 * @param data_socket_pair 一对连接的 AF_UNIX SOCK_STREAM 套接字
 *                        用于应用线程和 TCP 工作线程之间的数据传递
 * @param datagram_interface 数据报接口，用于读写网络数据包
 *                          可以是 UDP、IP 或以太网适配器
 */
template<TCPDatagramAdapter AdaptT>
TCPMinnowSocket<AdaptT>::TCPMinnowSocket( std::pair<FileDescriptor, FileDescriptor> data_socket_pair,
                                          AdaptT&& datagram_interface )
  : LocalStreamSocket( std::move( data_socket_pair.first ) )  // 应用侧套接字
  , _datagram_adapter( std::move( datagram_interface ) )      // 网络适配器
  , _thread_data( std::move( data_socket_pair.second ) )      // TCP 线程侧套接字
{
  // 设置为非阻塞模式，避免线程阻塞
  _thread_data.set_blocking( false );  // TCP 工作线程侧
  set_blocking( false );               // 应用线程侧
}

/**
 * 初始化 TCP 连接和事件循环
 *
 * 这个函数设置 TCP 连接的核心事件处理机制，实现了三个关键的数据流：
 * 1. 网络 -> TCP 连接（入站数据包处理）
 * 2. 应用 -> TCP 连接（出站数据处理）
 * 3. TCP 连接 -> 应用（重组后的数据传递）
 *
 * @param config TCP 连接配置参数
 */
template<TCPDatagramAdapter AdaptT>
void TCPMinnowSocket<AdaptT>::_initialize_TCP( const TCPConfig& config )
{
  _tcp.emplace( config ); // 创建 TCP 连接对象

  /* 设置事件循环 */

  /* 需要处理的三个关键事件： */
  //
  // 1) 接收到网络数据包（需要交给 TCPPeer::receive 方法处理）
  //
  // 2) 从本地应用接收到出站数据（通过 write() 调用）
  //    （需要从本地流套接字读取并交给 TCPPeer）
  //
  // 3) 由 Reassembler 重组的入站数据
  //    （需要从 inbound_stream 读取并写回本地流套接字给应用）

  /* 规切1：从网络接收 TCP 数据段并交给 TCP 连接处理 */
  _eventloop.add_rule(
    "receive TCP segment from the network", // 规则名称
    _datagram_adapter.fd(),                 // 监听的文件描述符
    Direction::In,                          // 可读事件
    [&] {
      // 从数据报适配器读取 TCP 数据段
      if ( auto seg = _datagram_adapter.read() ) {
        // 将数据段交给 TCP 连接处理，并提供发送回调
        _tcp->receive( std::move( seg.value() ), [&]( auto x ) { _datagram_adapter.write( x ); } );
      }


      /* 调试输出：检查出站数据是否已全部被确认 */
      if ( _thread_data.eof() and _tcp.value().sender().sequence_numbers_in_flight() == 0 and not _fully_acked ) {
        std::cerr << "DEBUG: minnow outbound stream to " << _datagram_adapter.config().destination.to_string()
                  << " has been fully acknowledged.\n";
        _fully_acked = true;
      }
    },
    [&] { return _tcp->active(); } ); // 仅在 TCP 连接活跃时执行

  /* 规切2：从应用管道读取数据并推送到 TCP 发送缓冲区 */
  _eventloop.add_rule(
    "push bytes to TCPPeer",              // 规则名称
    _thread_data,                          // 监听的文件描述符（线程间通信管道）
    Direction::In,                         // 可读事件
    [&] {
      std::string data;
      // 根据 TCP 发送缓冲区的可用容量设置数据大小
      data.resize( _tcp->outbound_writer().available_capacity() );

      // 从线程间通信管道读取应用数据
      _thread_data.read( data );

      // 将数据推送到 TCP 发送缓冲区
      _tcp->outbound_writer().push( move( data ) );

      // 检查应用是否关闭了输出流
      if ( _thread_data.eof() ) {
        _tcp->outbound_writer().close(); // 关闭 TCP 发送端
        _outbound_shutdown = true;        // 设置出站关闭标志

        /* 调试输出：显示出站流状态 */
        std::cerr << "DEBUG: minnow outbound stream to " << _datagram_adapter.config().destination.to_string()
                  << " finished (" << _tcp.value().sender().sequence_numbers_in_flight() << " seqno"
                  << ( _tcp.value().sender().sequence_numbers_in_flight() == 1 ? "" : "s" )
                  << " still in flight).\n";
      }


      // 触发 TCP 协议处理（发送数据、更新窗口等）
      _tcp->push( [&]( auto x ) { _datagram_adapter.write( x ); } );
    },
    /* 规切2 的触发条件：*/
    [&] {
      return ( _tcp->active() )                                    // TCP 连接活跃
             and ( not _outbound_shutdown )                        // 出站流未关闭
             and ( _tcp->outbound_writer().available_capacity() > 0 ); // 发送缓冲区有空间
    },
    /* 规切2 的取消回调：当管道关闭时执行 */
    [&] {
      _tcp->outbound_writer().close(); // 关闭 TCP 发送端
      _outbound_shutdown = true;        // 设置关闭标志
    },
    /* 规切2 的错误回调：当管道出错时执行 */
    [&] {
      std::cerr << "DEBUG: minnow outbound stream had error.\n";
      _tcp->outbound_writer().set_error(); // 设置错误状态
    } );

  /* 规切3：从 TCP 入站缓冲区读取数据并写入应用管道 */
  _eventloop.add_rule(
    "read bytes from inbound stream",     // 规则名称
    _thread_data,                          // 监听的文件描述符（线程间通信管道）
    Direction::Out,                        // 可写事件
    [&] {
      Reader& inbound = _tcp->inbound_reader(); // 获取 TCP 入站数据读取器

      /* 从入站流写入管道，处理部分写入的情况 */
      // （即，只移除实际写入的数据）
      if ( inbound.bytes_buffered() ) {
        const std::string_view buffer = inbound.peek();         // 查看缓冲区数据
        const auto bytes_written = _thread_data.write( buffer ); // 尝试写入管道
        inbound.pop( bytes_written );                           // 移除已写入的数据
      }

      /* 检查入站流是否结束或出错 */
      if ( inbound.is_finished() or inbound.has_error() ) {
        _thread_data.shutdown( SHUT_WR ); // 关闭管道的写入端
        _inbound_shutdown = true;         // 设置入站关闭标志

        /* 调试输出：显示入站流状态 */
        std::cerr << "DEBUG: minnow inbound stream from " << _datagram_adapter.config().destination.to_string()
                  << " finished " << ( inbound.has_error() ? "uncleanly.\n" : "cleanly.\n" );
      }
    },
    /* 规切3 的触发条件：*/
    [&] {
      return _tcp->inbound_reader().bytes_buffered()                    // 入站缓冲区有数据
             or ( ( _tcp->inbound_reader().is_finished()                // 或者入站流已结束
                    or _tcp->inbound_reader().has_error() )            // 或者入站流出错
                  and not _inbound_shutdown );                        // 且未设置关闭标志
    },
    /* 规切3 的取消回调：空函数 */
    [&] {},
    /* 规切3 的错误回调：当管道出错时执行 */
    [&] {
      std::cerr << "DEBUG: minnow inbound stream had error.\n";
      _tcp->inbound_reader().set_error(); // 设置入站流错误状态
    } );
}

/**
 * 套接字对辅助函数
 *
 * 调用 socketpair 系统调用创建一对相互连接的 Unix 域套接字
 * 用于线程间或进程间通信
 *
 * @param domain 套接字域（例如 AF_UNIX）
 * @param type 套接字类型（例如 SOCK_STREAM, SOCK_SEQPACKET）
 * @param protocol 协议类型（通常为 0）
 * @return 一对连接的套接字对象
 */
template<std::derived_from<Socket> SocketType>
inline std::pair<SocketType, SocketType> socket_pair_helper( int domain, int type, int protocol = 0 )
{
  std::array<int, 2> fds {}; // 存储原始文件描述符

  // 创建套接字对，失败时抛出异常
  CheckSystemCall( "socketpair", ::socketpair( domain, type, protocol, fds.data() ) );

  // 将原始文件描述符包装为 RAII 管理的套接字对象
  return { SocketType { FileDescriptor { fds[0] } }, SocketType { FileDescriptor { fds[1] } } };
}

/**
 * TCPMinnowSocket 简化构造函数
 *
 * 使用提供的数据报接口创建 TCP 套接字，内部自动创建
 * Unix 域套接字对用于线程间通信
 *
 * @param datagram_interface 底层接口（例如 UDP、IP 或以太网）
 */
template<TCPDatagramAdapter AdaptT>
TCPMinnowSocket<AdaptT>::TCPMinnowSocket( AdaptT&& datagram_interface )
  : TCPMinnowSocket( socket_pair_helper<LocalStreamSocket>( AF_UNIX, SOCK_STREAM ),
                     std::move( datagram_interface ) )
{}

/**
 * TCPMinnowSocket 析构函数
 *
 * 负责清理 TCP 套接字资源，特别是等待 TCP 工作线程结束。
 * 如果线程仍在运行，将强制中止并等待其结束。
 */
template<TCPDatagramAdapter AdaptT>
TCPMinnowSocket<AdaptT>::~TCPMinnowSocket()
{
  try {
    // 检查 TCP 工作线程是否仍在运行
    if ( _tcp_thread.joinable() ) {
      std::cerr << "Warning: unclean shutdown of TCPMinnowSocket\n";

      // 强制终止 TCP 工作线程
      _abort.store( true );  // 设置中止标志
      _tcp_thread.join();    // 等待线程结束
    }
  } catch ( const std::exception& e ) {
    std::cerr << "Exception destructing TCPMinnowSocket: " << e.what() << "\n";
  }
}

/**
 * 等待 TCP 连接关闭
 *
 * 这个方法将关闭应用侧套接字的读写端，并等待 TCP 工作线程
 * 正常结束。这是一个阻塞操作，直到 TCP 连接完全关闭。
 */
template<TCPDatagramAdapter AdaptT>
void TCPMinnowSocket<AdaptT>::wait_until_closed()
{
  shutdown( SHUT_RDWR ); // 关闭应用侧套接字的读写端

  // 等待 TCP 工作线程正常结束
  if ( _tcp_thread.joinable() ) {
    std::cerr << "DEBUG: minnow waiting for clean shutdown... ";
    _tcp_thread.join(); // 阻塞等待线程结束
    std::cerr << "done.\n";
  }
}

/**
 * 建立 TCP 连接（客户端模式）
 *
 * 初始化 TCP 连接，配置网络参数，并发起到远程服务器的连接。
 * 连接建立后将启动 TCP 工作线程处理后续通信。
 *
 * @param c_tcp TCP 连接配置参数
 * @param c_ad 文件描述符适配器配置参数
 */
template<TCPDatagramAdapter AdaptT>
void TCPMinnowSocket<AdaptT>::connect( const TCPConfig& c_tcp, const FdAdapterConfig& c_ad )
{
  // 检查是否已经初始化 TCP 连接
  if ( _tcp ) {
    throw std::runtime_error( "connect() with TCPConnection already initialized" );
  }

  // 初始化 TCP 连接和事件循环
  _initialize_TCP( c_tcp );

  // 设置数据报适配器的配置
  _datagram_adapter.config_mut() = c_ad;

  std::cerr << "DEBUG: minnow connecting to " << c_ad.destination.to_string() << "...\n";

  // 确保 TCP 连接初始化成功
  if ( not _tcp.has_value() ) {
    throw std::runtime_error( "TCPPeer not successfully initialized" );
  }

  // 发起 TCP 连接（发送 SYN 包）
  _tcp->push( [&]( auto x ) { _datagram_adapter.write( x ); } );

  // 检查连接状态：应该有一个在飞的序列号（SYN）
  if ( _tcp->sender().sequence_numbers_in_flight() != 1 ) {
    throw std::runtime_error( "After TCPConnection::connect(), expected sequence_numbers_in_flight() == 1" );
  }

  // 进入事件循环，等待连接建立（直到收到 SYN-ACK 并发送 ACK）
  _tcp_loop( [&] { return _tcp->sender().sequence_numbers_in_flight() == 1; } );

  // 检查连接结果
  if ( _tcp->inbound_reader().has_error() ) {
    std::cerr << "DEBUG: minnow error on connecting to " << c_ad.destination.to_string() << ".\n";
  } else {
    std::cerr << "DEBUG: minnow successfully connected to " << c_ad.destination.to_string() << ".\n";
  }

  // 启动 TCP 工作线程处理后续通信
  _tcp_thread = std::thread( &TCPMinnowSocket::_tcp_main, this );
}

/**
 * 监听并接受 TCP 连接（服务器模式）
 *
 * 初始化 TCP 连接，设置为监听模式，等待客户端连接请求。
 * 接受连接后将启动 TCP 工作线程处理后续通信。
 *
 * @param c_tcp TCP 连接配置参数
 * @param c_ad 文件描述符适配器配置参数
 */
template<TCPDatagramAdapter AdaptT>
void TCPMinnowSocket<AdaptT>::listen_and_accept( const TCPConfig& c_tcp, const FdAdapterConfig& c_ad )
{
  // 检查是否已经初始化 TCP 连接
  if ( _tcp ) {
    throw std::runtime_error( "listen_and_accept() with TCPConnection already initialized" );
  }

  // 初始化 TCP 连接和事件循环
  _initialize_TCP( c_tcp );

  // 设置数据报适配器的配置
  _datagram_adapter.config_mut() = c_ad;
  // 设置为监听模式
  _datagram_adapter.set_listening( true );

  std::cerr << "DEBUG: minnow listening for incoming connection...\n";

  // 进入事件循环，等待客户端连接
  // 直到收到 SYN 包并完成三次握手
  _tcp_loop( [&] {
    return ( not _tcp->has_ackno() )                        // 还没有收到确认号
           or ( _tcp->sender().sequence_numbers_in_flight() ); // 或者有在飞的数据
  } );

  std::cerr << "DEBUG: minnow new connection from " << _datagram_adapter.config().destination.to_string() << ".\n";

  // 启动 TCP 工作线程处理后续通信
  _tcp_thread = std::thread( &TCPMinnowSocket::_tcp_main, this );
}

/**
 * TCP 主工作线程函数
 *
 * 这个函数在独立的线程中运行，负责处理 TCP 连接的整个生命周期。
 * 它将运行事件循环直到 TCP 连接结束，然后清理资源。
 *
 * 线程职责：
 * 1. 处理所有网络 I/O 事件
 * 2. 管理 TCP 协议状态机
 * 3. 处理应用数据的双向传输
 * 4. 在连接结束时清理资源
 */
template<TCPDatagramAdapter AdaptT>
void TCPMinnowSocket<AdaptT>::_tcp_main()
{
  try {
    // 检查 TCP 连接是否已初始化
    if ( not _tcp.has_value() ) {
      throw std::runtime_error( "no TCP" );
    }

    // 进入主事件循环，直到连接结束
    _tcp_loop( [] { return true; } ); // 无限循环直到 TCP 连接不活跃

    // 关闭应用侧套接字，通知应用程序连接已结束
    shutdown( SHUT_RDWR );

    // 输出连接结束状态
    if ( not _tcp.value().active() ) {
      std::cerr << "DEBUG: minnow TCP connection finished "
                << ( _tcp->inbound_reader().has_error() ? "uncleanly.\n" : "cleanly.\n" );
    }

    // 释放 TCP 连接资源
    _tcp.reset();

  } catch ( const std::exception& e ) {
    std::cerr << "Exception in TCPConnection runner thread: " << e.what() << "\n";
    throw e; // 重新抛出异常
  }
}
