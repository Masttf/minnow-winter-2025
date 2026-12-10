#pragma once

#include "wrapping_integers.hh"

#include <optional>

/**
 * @brief 包含从 TCP 接收方发送给发送方的信息
 *
 * 该结构体包含三个字段：
 *
 * 1) 确认号（ackno）：TCPReceiver 所需的*下一个*序列号。
 *    这是一个可选字段，如果 TCPReceiver 尚未收到初始序列号（ISN），则为空。
 *
 * 2) 窗口大小（window_size）：TCP 接收方希望接收的序列号数量（若 ackno 存在，
 *    则从 ackno 开始计算）。最大值为 65,535（来自 `<cstdint>` 头文件的 UINT16_MAX）。
 *
 * 3) RST（重置）标志：若置位，表示流发生了错误，应中止连接。
 */
struct TCPReceiverMessage
{
  std::optional<Wrap32> ackno {};
  uint16_t window_size {};
  bool RST {};
};
