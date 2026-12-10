#pragma once

#include "address.hh"
#include "wrapping_integers.hh"

#include <cstddef>
#include <cstdint>

/** @brief TCP 发送方和接收方的配置 */
class TCPConfig
{
public:
  static constexpr size_t DEFAULT_CAPACITY = 64000; /**< 默认容量 */
  static constexpr size_t MAX_PAYLOAD_SIZE = 1000;  /**< 适用于真实互联网的保守最大载荷长度 */
  static constexpr uint16_t TIMEOUT_DFLT = 1000;    /**< 默认重传超时时间为 1 秒 */
  static constexpr unsigned MAX_RETX_ATTEMPTS = 8;  /**< 放弃前的最大重传次数 */

  uint16_t rt_timeout = TIMEOUT_DFLT;      /**< 初始重传超时时间（毫秒） */
  size_t recv_capacity = DEFAULT_CAPACITY; /**< 接收容量（字节） */
  size_t send_capacity = DEFAULT_CAPACITY; /**< 发送容量（字节） */
  Wrap32 isn { 137 };                      /**< 默认初始序列号 */
};

/** @brief 派生自 FdAdapter 的类的配置 */
class FdAdapterConfig
{
public:
  Address source { "0", 0 };      /**< 源地址与端口 */
  Address destination { "0", 0 }; /**< 目的地址与端口 */

  uint16_t loss_rate_dn = 0; /**< 下行丢包率（供 LossyFdAdapter 使用） */
  uint16_t loss_rate_up = 0; /**< 上行丢包率（供 LossyFdAdapter 使用） */
};
