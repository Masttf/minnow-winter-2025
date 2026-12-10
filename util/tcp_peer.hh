#pragma once

#include "tcp_config.hh"
#include "tcp_receiver.hh"
#include "tcp_receiver_message.hh"
#include "tcp_segment.hh"
#include "tcp_sender.hh"
#include "tcp_sender_message.hh"

#include <functional>
#include <optional>

class TCPPeer
{
  auto make_send( const auto& transmit )
  {
    return [&]( const TCPSenderMessage& x ) { send( x, transmit ); };
  }

public:
  explicit TCPPeer( const TCPConfig& cfg ) : cfg_( cfg ) {}

  Writer& outbound_writer() { return sender_.writer(); }
  Reader& inbound_reader() { return receiver_.reader(); }

  /** @brief push 和 tick 方法用于发送消息的 `transmit` 函数类型 */
  using TransmitFunction = std::function<void( TCPMessage )>;

  /**
   * @name 透传方法
   * @{
   */
  void push( const TransmitFunction& transmit ) { sender_.push( make_send( transmit ) ); }
  void tick( uint64_t t, const TransmitFunction& transmit )
  {
    cumulative_time_ += t;
    sender_.tick( t, make_send( transmit ) );
  }
  bool has_ackno() const { return receiver_.send().ackno.has_value(); }
  /** @} */

  /** @brief 对端是否仍处于活动状态？ */
  bool active() const
  {
    const bool any_errors = receiver_.reader().has_error() or sender_.writer().has_error();
    const bool sender_active = sender_.sequence_numbers_in_flight() or not sender_.reader().is_finished();
    const bool receiver_active = not receiver_.writer().is_closed();
    const bool lingering
      = linger_after_streams_finish_ and ( cumulative_time_ < time_of_last_receipt_ + 10UL * cfg_.rt_timeout );

    return ( not any_errors ) and ( sender_active or receiver_active or lingering );
  }

  void receive( TCPMessage msg, const TransmitFunction& transmit )
  {
    if ( not active() ) {
      return;
    }

    // 记录时间，以便在流结束后需要驻留（linger）时使用。
    time_of_last_receipt_ = cumulative_time_;

    // 若 SenderMessage 占用了序列号，确保进行回复。
    need_send_ |= ( msg.sender->sequence_length() > 0 );

    // 若 SenderMessage 为“保活（keep-alive）”报文（带有故意构造的无效 seqno），确保进行回复。
    // （注：标准 TCP 规则要求对任何不可接受的报文段都进行回复。）
    const auto our_ackno = receiver_.send().ackno;
    need_send_ |= ( our_ackno.has_value() and msg.sender->seqno + 1 == our_ackno.value() );

    // 将收到的 TCPSenderMessage 交给接收方。
    receiver_.receive( std::move( msg.sender ) );

    // 将收到的 TCPReceiverMessage 交给发送方。
    sender_.receive( msg.receiver );

    // 如有需要，发送回复。
    push( transmit );
    if ( need_send_ ) {
      send( sender_.make_empty_message(), transmit );
    }

    // 入站流是否在出站流之前结束？若是，则流结束后无需驻留（linger）。
    if ( receiver_.writer().is_closed() and not std::as_const( sender_ ).reader().is_finished() ) {
      linger_after_streams_finish_ = false;
    }
  }

  /**
   * @name 测试接口
   * @{
   */
  const TCPReceiver& receiver() const { return receiver_; }
  const TCPSender& sender() const { return sender_; }
  /** @} */

private:
  TCPConfig cfg_;
  TCPSender sender_ { ByteStream { cfg_.send_capacity }, cfg_.isn, cfg_.rt_timeout };
  TCPReceiver receiver_ { Reassembler { ByteStream { cfg_.recv_capacity } } };

  bool need_send_ {};

  void send( const TCPSenderMessage& sender_message, const TransmitFunction& transmit )
  {
    transmit( { borrow( sender_message ), receiver_.send() } );
    need_send_ = false;
  }

  bool linger_after_streams_finish_ { true }; /**< 某一方对端可能需要驻留（linger），以确保满足所有关闭条件 */
  uint64_t cumulative_time_ {};
  uint64_t time_of_last_receipt_ {};
};
