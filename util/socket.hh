#pragma once

#include "address.hh"
#include "file_descriptor.hh"

#include <functional>
#include <sys/socket.h>

/**
 * @brief 网络套接字（TCP、UDP 等）的基类。
 *
 * Socket 通常通过子类使用。使用示例请参见 TCPSocket 和 UDPSocket。
 */
class Socket : public FileDescriptor
{
private:
  /** @brief 获取套接字的本地地址或所连接的对端地址。 */
  Address get_address( const std::string& name_of_function,
                       const std::function<int( int, sockaddr*, socklen_t* )>& function ) const;

protected:
  /** @brief 通过 [socket(2)](@ref man2::socket) 构造套接字。 */
  Socket( int domain, int type, int protocol = 0 );

  /** @brief 从已有的文件描述符构造套接字。 */
  Socket( FileDescriptor&& fd, int domain, int type, int protocol = 0 );

  /** @brief 对 [getsockopt(2)](@ref man2::getsockopt) 的封装。 */
  template<typename option_type>
  socklen_t getsockopt( int level, int option, option_type& option_value ) const;

  /** @brief 对 [setsockopt(2)](@ref man2::setsockopt) 的封装。 */
  template<typename option_type>
  void setsockopt( int level, int option, const option_type& option_value );

  void setsockopt( int level, int option, std::string_view option_val );

public:
  /** @brief 使用 [bind(2)](@ref man2::bind) 将套接字绑定到指定地址（通常用于 listen/accept）。 */
  void bind( const Address& address );

  /** @brief 将套接字绑定到指定的网络设备。 */
  void bind_to_device( std::string_view device_name );

  /** @brief 使用 [connect(2)](@ref man2::connect) 将套接字连接到指定的对端地址。 */
  void connect( const Address& address );

  /** @brief 通过 [shutdown(2)](@ref man2::shutdown) 关闭套接字的读/写通道。 */
  void shutdown( int how );

  /** @brief 使用 [getsockname(2)](@ref man2::getsockname) 获取套接字的本地地址。 */
  Address local_address() const;
  /** @brief 使用 [getpeername(2)](@ref man2::getpeername) 获取套接字的对端地址。 */
  Address peer_address() const;

  /** @brief 通过 [SO_REUSEADDR](@ref man7::socket) 允许更快地复用本地地址。 */
  void set_reuseaddr();

  /** @brief 检查套接字错误（常见于非阻塞套接字）。 */
  void throw_if_error() const;
};

class DatagramSocket : public Socket
{
public:
  /** @brief 接收一个数据报以及发送方的 Address。 */
  void recv( Address& source_address, std::string& payload );

  /** @brief 向指定的 Address 发送一个数据报。 */
  void sendto( const Address& destination, std::string_view payload );

  /** @brief 向套接字已连接的地址发送数据报（必须先调用 connect()）。 */
  void send( std::string_view payload );

protected:
  DatagramSocket( int domain, int type, int protocol = 0 ) : Socket( domain, type, protocol ) {}

  /** @brief 从已有的文件描述符构造数据报套接字。 */
  DatagramSocket( FileDescriptor&& fd, int domain, int type, int protocol = 0 )
    : Socket( std::move( fd ), domain, type, protocol )
  {}
};

/** @brief 对 [UDP 套接字](@ref man7::udp) 的封装。 */
class UDPSocket : public DatagramSocket
{
  /** @param[in] fd 用于构造套接字的 FileDescriptor */
  explicit UDPSocket( FileDescriptor&& fd ) : DatagramSocket( std::move( fd ), AF_INET, SOCK_DGRAM ) {}

public:
  /** @brief 默认构造函数：构造一个未绑定、未连接的 UDP 套接字。 */
  UDPSocket() : DatagramSocket( AF_INET, SOCK_DGRAM ) {}
};

/** @brief 对 [TCP 套接字](@ref man7::tcp) 的封装。 */
class TCPSocket : public Socket
{
private:
  /**
   * @brief 从 FileDescriptor 构造 TCP 套接字（供 accept() 使用）
   *
   * @param[in] fd 用于构造套接字的 FileDescriptor
   */
  explicit TCPSocket( FileDescriptor&& fd ) : Socket( std::move( fd ), AF_INET, SOCK_STREAM, IPPROTO_TCP ) {}

public:
  /** @brief 默认构造函数：构造一个未绑定、未连接的 TCP 套接字。 */
  TCPSocket() : Socket( AF_INET, SOCK_STREAM ) {}

  /** @brief 将套接字标记为监听传入连接。 */
  void listen( int backlog = 16 );

  /** @brief 接受一个新的传入连接。 */
  TCPSocket accept();
};

/** @brief 对 [分组套接字](@ref man7:packet) 的封装。 */
class PacketSocket : public DatagramSocket
{
public:
  PacketSocket( const int type, const int protocol ) : DatagramSocket( AF_PACKET, type, protocol ) {}

  void set_promiscuous();
};

/** @brief 对 [Unix 域流套接字](@ref man7::unix) 的封装。 */
class LocalStreamSocket : public Socket
{
public:
  /** @brief 从已有的文件描述符构造本地流套接字。 */
  explicit LocalStreamSocket( FileDescriptor&& fd ) : Socket( std::move( fd ), AF_UNIX, SOCK_STREAM ) {}
};

/** @brief 对 [Unix 域数据报套接字](@ref man7::unix) 的封装。 */
class LocalDatagramSocket : public DatagramSocket
{
  /** @param[in] fd 用于构造套接字的 FileDescriptor */
  explicit LocalDatagramSocket( FileDescriptor&& fd ) : DatagramSocket( std::move( fd ), AF_UNIX, SOCK_DGRAM ) {}

public:
  /** @brief 默认构造函数：构造一个未绑定、未连接的套接字。 */
  LocalDatagramSocket() : DatagramSocket( AF_UNIX, SOCK_DGRAM ) {}
};
