#pragma once

#include "byte_stream.hh"
#include "tcp_receiver_message.hh"
#include "tcp_sender_message.hh"

#include <functional>

class TCPSender
{
public:
  /** @brief 使用给定的默认重传超时（RTO）和初始序列号（ISN）构造 TCPSender */
  TCPSender( ByteStream&& input, Wrap32 isn, uint64_t initial_RTO_ms )
    : input_( std::move( input ) ), isn_( isn ), initial_RTO_ms_( initial_RTO_ms )
  {}

  /** @brief 生成一个空的 TCPSenderMessage */
  TCPSenderMessage make_empty_message() const;

  /** @brief 接收并处理来自对端接收器的 TCPReceiverMessage */
  void receive( const TCPReceiverMessage& msg );

  /** @brief push 和 tick 方法用于发送消息的 `transmit` 函数类型 */
  using TransmitFunction = std::function<void( const TCPSenderMessage& )>;

  /** @brief 从出站字节流推送字节 */
  void push( const TransmitFunction& transmit );

  /** @brief 距离上次调用 tick() 方法已过去指定的毫秒数 */
  void tick( uint64_t ms_since_last_tick, const TransmitFunction& transmit );

  // 访问器
  uint64_t sequence_numbers_in_flight() const;  /**< 用于测试：当前有多少个在途（未确认）的序列号 */
  uint64_t consecutive_retransmissions() const; /**< 用于测试：已发生多少次连续重传 */
  const Writer& writer() const { return input_.writer(); }
  const Reader& reader() const { return input_.reader(); }
  Writer& writer() { return input_.writer(); }

private:
  Reader& reader() { return input_.reader(); }

  ByteStream input_;
  Wrap32 isn_;
  uint64_t window_size_ {1};
  bool syn_sent_ {false};
  bool fin_sent_ {false};
  uint64_t next_abs_seqno {0};
  // 未确认的ack
  std::deque<TCPSenderMessage> outstanding_ {};
  
  uint64_t rec_ackno {0};

  // 定时器
  uint64_t initial_RTO_ms_;
  uint64_t cur_RTO_ms_ {0};
  bool timer_running {false};
  uint64_t elapsed_ms_ {0};
  uint64_t count_ {0}; // 连续重传计数
};
