#pragma once

#include "ethernet_frame.hh"
#include "ipv4_datagram.hh"
#include "parser.hh"
#include "ref.hh"

#include <numeric>
#include <ranges>
#include <string>
#include <vector>

/**
 * @brief 序列化任意对象的辅助函数（无需调用方自行构造 Serializer）
 *
 * 示例：
 * @code
 * ethernet_frame.payload = serialize( internet_datagram );
 * @endcode
 */
template<class T>
std::vector<Ref<std::string>> serialize( const T& obj )
{
  Serializer s;
  obj.serialize( s );
  return s.finish();
}

/**
 * @brief 解析任意对象的辅助函数（无需调用方自行构造 Parser）
 *
 * 示例：
 * @code
 * InternetDatagram internet_datagram;
 * if ( parse( internet_datagram, ethernet_frame.payload ) ) {
 *   // 处理 internet_datagram
 * }
 * @endcode
 *
 * @return 解析成功返回 true
 */
template<class T, typename... Targs>
[[nodiscard]] bool parse( T& obj, auto&& buffers, Targs&&... Fargs )
{
  Parser p { std::forward<decltype( buffers )>( buffers ) };
  obj.parse( p, std::forward<Targs>( Fargs )... );
  return not p.has_error();
}

/** @brief 将一系列缓冲区拼接为单个字符串 */
std::string concat( std::ranges::range auto&& r )
{
  std::string ret;
  for ( const auto& x : r ) {
    ret.append( x );
  }
  return ret;
}

/** @brief 美化打印字符串（转义不可打印字符，并限制最大长度） */
std::string pretty_print( std::string_view str, size_t max_length = 32 );

/** @brief 将以太网帧汇总为摘要字符串 */
std::string summary( const EthernetFrame& frame );

/** @brief 显式复制（“克隆”）以太网帧或数据报 */
inline EthernetFrame clone( const EthernetFrame& x )
{
  auto duplicate_payload = x.payload | std::views::transform( []( auto& i ) { return i.get(); } );
  return { x.header, { duplicate_payload.begin(), duplicate_payload.end() } };
}

inline InternetDatagram clone( const InternetDatagram& x )
{
  auto duplicate_payload = x.payload | std::views::transform( []( auto& i ) { return i.get(); } );
  return { x.header, { duplicate_payload.begin(), duplicate_payload.end() } };
}
