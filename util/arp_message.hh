#pragma once

#include "ethernet_header.hh"
#include "ipv4_header.hh"
#include "parser.hh"

/** @brief [ARP](@ref rfc::rfc826) 消息 */
struct ARPMessage
{
  static constexpr size_t LENGTH = 28;         /**< ARP 消息长度（字节） */
  static constexpr uint16_t TYPE_ETHERNET = 1; /**< 链路层协议为以太网/Wi-Fi 时的 ARP 类型 */
  static constexpr uint16_t OPCODE_REQUEST = 1;
  static constexpr uint16_t OPCODE_REPLY = 2;

  uint16_t hardware_type = TYPE_ETHERNET;             /**< 链路层协议类型（通常为以太网/Wi-Fi） */
  uint16_t protocol_type = EthernetHeader::TYPE_IPv4; /**< 网络层协议类型（通常为 IPv4） */
  uint8_t hardware_address_size = sizeof( EthernetHeader::src );
  uint8_t protocol_address_size = sizeof( IPv4Header::src );
  uint16_t opcode {}; /**< 请求或应答操作码 */

  EthernetAddress sender_ethernet_address {};
  uint32_t sender_ip_address {};

  EthernetAddress target_ethernet_address {};
  uint32_t target_ip_address {};

  /** @brief 返回人类可读格式的 ARP 消息字符串 */
  std::string to_string() const;

  /** @brief 解析器是否支持该类型的 ARP 消息 */
  bool supported() const;

  void parse( Parser& parser );
  void serialize( Serializer& serializer ) const;
};
