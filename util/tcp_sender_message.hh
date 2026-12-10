#pragma once

#include "wrapping_integers.hh"

#include <string>

/**
 * @brief 包含从 TCP 发送方发送给接收方的信息
 *
 * 该结构体包含五个字段：
 *
 * 1) 报文段起始位置的序列号（seqno）：若 SYN 标志置位，则这是 SYN 标志的序列号；
 *    否则，这是载荷起始位置的序列号。
 *
 * 2) SYN 标志：若置位，表示该报文段是字节流的起始，且 seqno 字段包含初始序列号（ISN），即零点。
 *
 * 3) 载荷（payload）：字节流的一个子串（可能为空）。
 *
 * 4) FIN 标志：若置位，表示该载荷代表字节流的结束。
 *
 * 5) RST（重置）标志：若置位，表示流发生了错误，应中止连接。
 */
struct TCPSenderMessage
{
  Wrap32 seqno { 0 };

  bool SYN {};
  std::string payload {};
  bool FIN {};

  bool RST {};

  /** @brief 返回该报文段占用的序列号数量 */
  size_t sequence_length() const { return SYN + payload.size() + FIN; }
};
