#pragma once

#include "reassembler.hh"
#include "tcp_receiver_message.hh"
#include "tcp_sender_message.hh"
#include <optional>

class TCPReceiver
{
public:
  /** @brief 使用指定的 Reassembler 构造 TCPReceiver */
  explicit TCPReceiver( Reassembler&& reassembler ) : reassembler_( std::move( reassembler ) ) {}

  /**
   * @brief 接收 TCPSenderMessage，并将其载荷按正确的流索引插入 Reassembler
   */
  void receive( TCPSenderMessage message );

  /** @brief 生成发送给对端 TCPSender 的 TCPReceiverMessage */
  TCPReceiverMessage send() const;

  /**
   * @name 访问输出状态与接口
   * @{
   */
  const Reassembler& reassembler() const { return reassembler_; }
  Reader& reader() { return reassembler_.reader(); }
  const Reader& reader() const { return reassembler_.reader(); }
  const Writer& writer() const { return reassembler_.writer(); }
  /** @} */

private:
  Reassembler reassembler_;
  std::optional<Wrap32> isn_ {};
};
