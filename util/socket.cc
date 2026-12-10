#include "socket.hh"

#include "exception.hh"

#include <linux/if_packet.h>
#include <stdexcept>

using namespace std;

/**
 * @brief 构造指定协议域和类型的套接字（供子类调用）
 *
 * @param[in] domain 参见 [socket(7)](@ref man7::socket) 中的说明，通常为 `AF_INET` 或 `AF_UNIX`
 * @param[in] type 参见 [socket(7)](@ref man7::socket) 中的说明
 */
Socket::Socket( const int domain, const int type, const int protocol )
  : FileDescriptor( ::CheckSystemCall( "socket", socket( domain, type, protocol ) ) )
{}

/**
 * @brief 从文件描述符构造套接字
 *
 * @param[in] fd 用于构造的 FileDescriptor
 * @param[in] domain `fd` 的协议域；若与实际值不匹配则抛出 std::runtime_error
 * @param[in] type `fd` 的套接字类型；若与实际值不匹配则抛出 std::runtime_error
 * @param[in] protocol `fd` 的协议类型；若与实际值不匹配则抛出 std::runtime_error
 */
Socket::Socket( FileDescriptor&& fd, int domain, int type, int protocol ) // NOLINT(*-swappable-parameters)
  : FileDescriptor( move( fd ) )
{
  int actual_value {};
  socklen_t len {};

  // 校验协议域
  len = getsockopt( SOL_SOCKET, SO_DOMAIN, actual_value );
  if ( ( len != sizeof( actual_value ) ) or ( actual_value != domain ) ) {
    throw runtime_error( "socket domain mismatch" );
  }

  // 校验套接字类型
  len = getsockopt( SOL_SOCKET, SO_TYPE, actual_value );
  if ( ( len != sizeof( actual_value ) ) or ( actual_value != type ) ) {
    throw runtime_error( "socket type mismatch" );
  }

  // 校验协议
  len = getsockopt( SOL_SOCKET, SO_PROTOCOL, actual_value );
  if ( ( len != sizeof( actual_value ) ) or ( actual_value != protocol ) ) {
    throw runtime_error( "socket protocol mismatch" );
  }
}

/**
 * @brief 获取套接字的本地地址或所连接的对端地址
 *
 * @param[in] name_of_function 待调用函数的名称（传递给 CheckSystemCall() 的字符串）
 * @param[in] function 指向系统调用函数的指针
 * @return 请求获取的 Address
 */
Address Socket::get_address( const string& name_of_function,
                             const function<int( int, sockaddr*, socklen_t* )>& function ) const
{
  Address::Raw address;
  socklen_t size = sizeof( address );

  CheckSystemCall( name_of_function, function( fd_num(), address, &size ) );

  return Address { address, size };
}

/** @return 套接字的本地 Address */
Address Socket::local_address() const
{
  return get_address( "getsockname", getsockname );
}

/** @return 套接字对端的 Address */
Address Socket::peer_address() const
{
  return get_address( "getpeername", getpeername );
}

/**
 * @brief 将套接字绑定到指定的本地地址（通常用于 listen/accept）
 *
 * @param[in] address 要绑定的本地 Address
 */
void Socket::bind( const Address& address )
{
  CheckSystemCall( "bind", ::bind( fd_num(), address.raw(), address.size() ) );
}

void Socket::bind_to_device( const string_view device_name )
{
  setsockopt( SOL_SOCKET, SO_BINDTODEVICE, device_name );
}

/**
 * @brief 将套接字连接到指定的对端地址
 *
 * @param[in] address 对端的 Address
 */
void Socket::connect( const Address& address )
{
  CheckSystemCall( "connect", ::connect( fd_num(), address.raw(), address.size() ) );
}

/**
 * @brief 按指定方式关闭套接字
 *
 * @param[in] how 可取 `SHUT_RD`、`SHUT_WR` 或 `SHUT_RDWR`；参见 [shutdown(2)](@ref man2::shutdown)
 */
void Socket::shutdown( const int how )
{
  CheckSystemCall( "shutdown", ::shutdown( fd_num(), how ) );
  switch ( how ) {
    case SHUT_RD:
      register_read();
      break;
    case SHUT_WR:
      register_write();
      break;
    case SHUT_RDWR:
      register_read();
      register_write();
      break;
    default:
      throw runtime_error( "Socket::shutdown() called with invalid `how`" );
  }
}

/** @note 如果 payload 空间不足以容纳接收到的数据报，此方法将抛出 std::runtime_error */
void DatagramSocket::recv( Address& source_address, string& payload )
{
  // 接收源地址和载荷
  Address::Raw datagram_source_address;
  socklen_t fromlen = sizeof( datagram_source_address );

  payload.clear();
  payload.resize( kReadBufferSize );

  const ssize_t recv_len = CheckSystemCall(
    "recvfrom",
    ::recvfrom( fd_num(), payload.data(), payload.size(), MSG_TRUNC, datagram_source_address, &fromlen ) );

  if ( recv_len > static_cast<ssize_t>( payload.size() ) ) {
    throw runtime_error( "recvfrom (oversized datagram)" );
  }

  register_read();
  source_address = { datagram_source_address, fromlen };
  payload.resize( recv_len );
}

void DatagramSocket::sendto( const Address& destination, const string_view payload )
{
  CheckSystemCall(
    "sendto", ::sendto( fd_num(), payload.data(), payload.length(), 0, destination.raw(), destination.size() ) );
  register_write();
}

void DatagramSocket::send( const string_view payload )
{
  CheckSystemCall( "send", ::send( fd_num(), payload.data(), payload.length(), 0 ) );
  register_write();
}

/**
 * @brief 将套接字标记为监听传入连接
 *
 * @param[in] backlog 等待连接队列的最大长度（参见 [listen(2)](@ref man2::listen)）
 */
void TCPSocket::listen( const int backlog )
{
  CheckSystemCall( "listen", ::listen( fd_num(), backlog ) );
}

/**
 * @brief 接受一个新的传入连接
 *
 * @return 已连接到对端的新 TCPSocket
 * @note 此函数会阻塞，直到有新的连接可用
 */
TCPSocket TCPSocket::accept()
{
  register_read();
  return TCPSocket( FileDescriptor( CheckSystemCall( "accept", ::accept( fd_num(), nullptr, nullptr ) ) ) );
}

/** @brief 获取套接字选项。 */
template<typename option_type>
socklen_t Socket::getsockopt( const int level, const int option, option_type& option_value ) const
{
  socklen_t optlen = sizeof( option_value );
  CheckSystemCall( "getsockopt", ::getsockopt( fd_num(), level, option, &option_value, &optlen ) );
  return optlen;
}

/**
 * @brief 设置套接字选项
 *
 * 详情参见 [setsockopt(2)](@ref man2::setsockopt)。
 *
 * @param[in] level 选项所在的协议层级
 * @param[in] option 要设置的单个选项
 * @param[in] option_value 要设置的选项值
 */
template<typename option_type>
void Socket::setsockopt( const int level, const int option, const option_type& option_value )
{
  CheckSystemCall( "setsockopt", ::setsockopt( fd_num(), level, option, &option_value, sizeof( option_value ) ) );
}

/** @brief 设置长度仅在运行时确定的套接字选项。 */
void Socket::setsockopt( const int level, const int option, const string_view option_val )
{
  CheckSystemCall( "setsockopt", ::setsockopt( fd_num(), level, option, option_val.data(), option_val.size() ) );
}

/**
 * @brief 允许更快地复用本地地址（以略微降低健壮性为代价）
 *
 * @note 使用 `SO_REUSEADDR` 可能会降低应用程序的健壮性
 */
void Socket::set_reuseaddr()
{
  setsockopt( SOL_SOCKET, SO_REUSEADDR, int { true } );
}

void Socket::throw_if_error() const
{
  int socket_error = 0;
  const socklen_t len = getsockopt( SOL_SOCKET, SO_ERROR, socket_error );
  if ( len != sizeof( socket_error ) ) {
    throw runtime_error( "unexpected length from getsockopt: " + to_string( len ) );
  }

  if ( socket_error ) {
    throw unix_error( "socket error", socket_error );
  }
}

void PacketSocket::set_promiscuous()
{
  setsockopt( SOL_PACKET,
              PACKET_ADD_MEMBERSHIP,
              packet_mreq { local_address().as<sockaddr_ll>()->sll_ifindex, PACKET_MR_PROMISC, {}, {} } );
}
