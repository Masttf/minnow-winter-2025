#pragma once

#include <cstddef>
#include <cstdint>
#include <netdb.h>
#include <string>
#include <sys/socket.h>
#include <utility>

/** @brief 对 [IPv4 地址](@ref man7::ip) 与 DNS 操作的封装。 */
class Address
{
public:
  /**
   * @brief 对 [sockaddr_storage](@ref man7::socket) 的封装。
   *
   * `sockaddr_storage` 具有足够的空间来存储任意套接字地址（IPv4 或 IPv6）。
   */
  class Raw
  {
  public:
    sockaddr_storage storage {}; /**< 被封装的底层结构体本身。 */
    // NOLINTBEGIN (*-explicit-*)
    operator sockaddr*();
    operator const sockaddr*() const;
    // NOLINTEND (*-explicit-*)
  };

private:
  socklen_t _size; /**< 被封装地址的大小。 */
  Raw _address {}; /**< 包含地址的封装 [sockaddr_storage](@ref man7::socket)。 */

  /** @brief 根据 IP/主机名、服务/端口以及解析器提示信息构造地址。 */
  Address( const std::string& node, const std::string& service, const addrinfo& hints );

public:
  /** @brief 通过解析主机名和服务名构造地址。 */
  Address( const std::string& hostname, const std::string& service );

  /** @brief 根据点分十进制 IP 字符串（如 `"18.243.0.1"`）和数字端口号构造地址。 */
  explicit Address( const std::string& ip, std::uint16_t port = 0 );

  /** @brief 根据 [sockaddr *](@ref man7::socket) 构造地址。 */
  Address( const sockaddr* addr, std::size_t size );

  /** @brief 相等性比较。 */
  bool operator==( const Address& other ) const;
  bool operator!=( const Address& other ) const { return not operator==( other ); }

  /**
   * @name 转换方法
   * @{
   */

  /** @brief 返回点分十进制 IP 地址字符串（如 `"18.243.0.1"`）和数字端口号。 */
  std::pair<std::string, uint16_t> ip_port() const;
  /** @brief 返回点分十进制 IP 地址字符串（如 `"18.243.0.1"`）。 */
  std::string ip() const { return ip_port().first; }
  /** @brief 返回数字端口号（主机字节序）。 */
  uint16_t port() const { return ip_port().second; }
  /** @brief 返回整数形式的数值 IP 地址（即[主机字节序](@ref man3::byteorder)）。 */
  uint32_t ipv4_numeric() const;
  /** @brief 根据 32 位原始数值 IP 地址创建 Address。 */
  static Address from_ipv4_numeric( uint32_t ip_address );
  /** @brief 返回人类可读的地址字符串，例如 `"8.8.8.8:53"`。 */
  std::string to_string() const;
  /** @} */

  /**
   * @name 底层操作
   * @{
   */

  /** @brief 返回底层地址存储空间的大小。 */
  socklen_t size() const { return _size; }
  /** @brief 返回指向底层套接字地址存储的常量指针。 */
  const sockaddr* raw() const { return static_cast<const sockaddr*>( _address ); }
  /** @brief 安全地转换为底层 sockaddr 类型。 */
  template<typename sockaddr_type>
  const sockaddr_type* as() const;

  /** @} */
};
