#include "address.hh"

#include "exception.hh"

#include <array>
#include <cstring>
#include <linux/if_packet.h>
#include <memory>
#include <netdb.h>
#include <stdexcept>
#include <sys/socket.h>
#include <system_error>

using namespace std;

/** @brief 将 Raw 转换为 `sockaddr *`。 */
Address::Raw::operator sockaddr*()
{
  return reinterpret_cast<sockaddr*>( &storage ); // NOLINT(*-reinterpret-cast)
}

/** @brief 将 Raw 转换为 `const sockaddr *`。 */
Address::Raw::operator const sockaddr*() const
{
  return reinterpret_cast<const sockaddr*>( &storage ); // NOLINT(*-reinterpret-cast)
}

/**
 * @param[in] addr 指向原始套接字地址的指针
 * @param[in] size `addr` 的字节长度
 */
Address::Address( const sockaddr* addr, const size_t size ) : _size( size )
{
  // 确保传入的 sockaddr 能够放入存储空间
  if ( size > sizeof( _address.storage ) ) {
    throw runtime_error( "invalid sockaddr size" );
  }

  memcpy( &_address.storage, addr, size );
}

/** @brief 用于 getaddrinfo 和 getnameinfo 失败的错误类别。 */
class gai_error_category : public error_category
{
public:
  /** @brief 返回所封装错误类别的名称。 */
  const char* name() const noexcept override { return "gai_error_category"; }
  /**
   * @brief 返回错误信息
   *
   * @param[in] return_value [getaddrinfo(3)](@ref man3::getaddrinfo)
   *                         或 [getnameinfo(3)](@ref man3::getnameinfo) 返回的错误码
   */
  string message( const int return_value ) const noexcept override { return gai_strerror( return_value ); }
};

/**
 * @param[in] node 主机名或点分十进制地址
 * @param[in] service 服务名或数字端口字符串
 * @param[in] hints 用于解析所提供名称的条件提示
 */
Address::Address( const string& node, const string& service, const addrinfo& hints ) : _size()
{
  // 准备接收解析结果
  addrinfo* resolved_address = nullptr;

  // 查找主机名和/或服务名
  const int gai_ret = getaddrinfo( node.c_str(), service.c_str(), &hints, &resolved_address );
  if ( gai_ret != 0 ) {
    throw tagged_error( gai_error_category(), "getaddrinfo(" + node + ", " + service + ")", gai_ret );
  }

  // 如果解析成功，应当至少包含一条结果
  if ( resolved_address == nullptr ) {
    throw runtime_error( "getaddrinfo returned successfully but with no results" );
  }

  // 用智能指针托管 resolved_address，确保在抛出异常时也能正确释放
  auto addrinfo_deleter = []( addrinfo* const x ) { freeaddrinfo( x ); };
  unique_ptr<addrinfo, decltype( addrinfo_deleter )> wrapped_address( resolved_address, move( addrinfo_deleter ) );

  // 赋值给私有成员（同时确保长度合法）
  *this = Address( wrapped_address->ai_addr, wrapped_address->ai_addrlen );
}

/**
 * @brief 构造包含 [getaddrinfo(3)](@ref man3::getaddrinfo) 提示信息的 `struct addrinfo`
 *
 * @param[in] ai_flags [struct addrinfo](@ref man3::getaddrinfo) 中 `ai_flags` 字段的值
 * @param[in] ai_family [struct addrinfo](@ref man3::getaddrinfo) 中 `ai_family` 字段的值
 */
inline addrinfo make_hints( int ai_flags, int ai_family ) // NOLINT(*-swappable-parameters)
{
  addrinfo hints {}; // 值初始化为全零
  hints.ai_flags = ai_flags;
  hints.ai_family = ai_family;
  return hints;
}

/**
 * @param[in] hostname 待解析的主机名
 * @param[in] service 服务名（来自 `/etc/services`，例如 `"http"` 对应 80 端口）
 */
Address::Address( const string& hostname, const string& service )
  : Address( hostname, service, make_hints( AI_ALL, AF_INET ) )
{}

/**
 * @param[in] ip 点分十进制格式的 IP 地址（如 `"1.1.1.1"`）
 * @param[in] port 端口号
 */
Address::Address( const string& ip, const uint16_t port )
  // 告知 getaddrinfo 不进行任何域名或服务名解析
  : Address( ip, ::to_string( port ), make_hints( AI_NUMERICHOST | AI_NUMERICSERV, AF_INET ) )
{}

// 访问器
pair<string, uint16_t> Address::ip_port() const
{
  if ( _address.storage.ss_family != AF_INET and _address.storage.ss_family != AF_INET6 ) {
    throw runtime_error( "Address::ip_port() called on non-Internet address" );
  }

  array<char, NI_MAXHOST> ip {};
  array<char, NI_MAXSERV> port {};

  const int gni_ret = getnameinfo( static_cast<const sockaddr*>( _address ),
                                   _size,
                                   ip.data(),
                                   ip.size(),
                                   port.data(),
                                   port.size(),
                                   NI_NUMERICHOST | NI_NUMERICSERV );
  if ( gni_ret != 0 ) {
    throw tagged_error( gai_error_category(), "getnameinfo", gni_ret );
  }

  return { ip.data(), stoi( port.data() ) };
}

string Address::to_string() const
{
  if ( _address.storage.ss_family == AF_INET or _address.storage.ss_family == AF_INET6 ) {
    const auto ip_and_port = ip_port();
    return ip_and_port.first + ":" + ::to_string( ip_and_port.second );
  }

  return "(non-Internet address)";
}

uint32_t Address::ipv4_numeric() const
{
  if ( _address.storage.ss_family != AF_INET or _size != sizeof( sockaddr_in ) ) {
    throw runtime_error( "ipv4_numeric called on non-IPV4 address" );
  }

  sockaddr_in ipv4_addr {};
  memcpy( &ipv4_addr, &_address.storage, _size );

  return be32toh( ipv4_addr.sin_addr.s_addr );
}

Address Address::from_ipv4_numeric( const uint32_t ip_address )
{
  sockaddr_in ipv4_addr {};
  ipv4_addr.sin_family = AF_INET;
  ipv4_addr.sin_addr.s_addr = htobe32( ip_address );

  return { reinterpret_cast<sockaddr*>( &ipv4_addr ), sizeof( ipv4_addr ) }; // NOLINT(*-reinterpret-cast)
}

// 相等性比较
bool Address::operator==( const Address& other ) const
{
  if ( _size != other._size ) {
    return false;
  }

  return 0 == memcmp( &_address, &other._address, _size );
}

/** @brief 各 sockaddr 类型对应的地址族。 */
template<typename sockaddr_type>
constexpr int sockaddr_family = -1;

template<>
constexpr int sockaddr_family<sockaddr_in> = AF_INET;

template<>
constexpr int sockaddr_family<sockaddr_in6> = AF_INET6;

template<>
constexpr int sockaddr_family<sockaddr_ll> = AF_PACKET;

/** @brief 安全地将地址转换为对应的底层 sockaddr 类型。 */
template<typename sockaddr_type>
const sockaddr_type* Address::as() const
{
  const sockaddr* raw { _address };
  if ( sizeof( sockaddr_type ) < size() or raw->sa_family != sockaddr_family<sockaddr_type> ) {
    throw runtime_error( "Address::as() conversion failure" );
  }

  return reinterpret_cast<const sockaddr_type*>( raw ); // NOLINT(*-reinterpret-cast)
}

template const sockaddr_in* Address::as<sockaddr_in>() const;
template const sockaddr_in6* Address::as<sockaddr_in6>() const;
template const sockaddr_ll* Address::as<sockaddr_ll>() const;
