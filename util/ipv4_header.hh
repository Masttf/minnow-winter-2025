#pragma once

#include "parser.hh"

#include <cstddef>
#include <cstdint>
#include <string>

/** @brief IPv4 因特网数据报头部（注：不支持 IP 选项） */
struct IPv4Header
{
  static constexpr uint8_t LENGTH = 20;       /**< 不含选项的 IPv4 头部长度 */
  static constexpr uint8_t DEFAULT_TTL = 128; /**< 合理的默认 TTL 值 */
  static constexpr uint8_t PROTO_TCP = 6;     /**< TCP 的协议号 */

  static constexpr uint64_t serialized_length() { return LENGTH; }

  /*
   *   0                   1                   2                   3
   *   0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
   *  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
   *  |Version|  IHL  |Type of Service|          Total Length         |
   *  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
   *  |         Identification        |Flags|      Fragment Offset    |
   *  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
   *  |  Time to Live |    Protocol   |         Header Checksum       |
   *  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
   *  |                       Source Address                          |
   *  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
   *  |                    Destination Address                        |
   *  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
   *  |                    Options                    |    Padding    |
   *  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
   */

  // IPv4 头部字段
  uint8_t ver = 4;           /**< IP 版本 */
  uint8_t hlen = LENGTH / 4; /**< 头部长度（以 32 位为单位） */
  uint8_t tos = 0;           /**< 服务类型 */
  uint16_t len = 0;          /**< 数据包总长度 */
  uint16_t id = 0;           /**< 标识符 */
  bool df = true;            /**< 不分片（don't fragment）标志 */
  bool mf = false;           /**< 更多分片（more fragments）标志 */
  uint16_t offset = 0;       /**< 分片偏移字段 */
  uint8_t ttl = DEFAULT_TTL; /**< 生存时间（TTL）字段 */
  uint8_t proto = PROTO_TCP; /**< 协议字段 */
  uint16_t cksum = 0;        /**< 校验和字段 */
  uint32_t src = 0;          /**< 源地址 */
  uint32_t dst = 0;          /**< 目的地址 */

  /** @brief 载荷长度 */
  uint16_t payload_length() const;

  /** @brief 伪头部对 TCP 校验和的贡献值 */
  uint32_t pseudo_checksum() const;

  /** @brief 将校验和设置为正确的值 */
  void compute_checksum();

  /** @brief 返回人类可读格式的头部字符串 */
  std::string to_string() const;

  void parse( Parser& parser );
  void serialize( Serializer& serializer ) const;
};
