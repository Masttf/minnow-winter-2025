#pragma once

#include "parser.hh"

#include <array>
#include <cstdint>
#include <string>

/** @brief 以太网地址辅助类型（6 字节数组） */
using EthernetAddress = std::array<uint8_t, 6>;

/** @brief 以太网广播地址（ff:ff:ff:ff:ff:ff） */
constexpr EthernetAddress ETHERNET_BROADCAST = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };

/** @brief EthernetAddress 的可打印字符串表示 */
std::string to_string( EthernetAddress address );

/** @brief 以太网帧头部 */
struct EthernetHeader
{
  static constexpr uint8_t LENGTH = 14;        /**< 以太网头部长度（字节） */
  static constexpr uint16_t TYPE_IPv4 = 0x800; /**< [IPv4](@ref rfc::rfc791) 的类型编号 */
  static constexpr uint16_t TYPE_ARP = 0x806;  /**< [ARP](@ref rfc::rfc826) 的类型编号 */

  EthernetAddress dst;
  EthernetAddress src;
  uint16_t type;

  /** @brief 返回人类可读格式的头部字符串 */
  std::string to_string() const;

  void parse( Parser& parser );
  void serialize( Serializer& serializer ) const;
};
