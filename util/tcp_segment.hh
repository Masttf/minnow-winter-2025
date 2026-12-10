#pragma once

#include "parser.hh"
#include "ref.hh"
#include "tcp_receiver_message.hh"
#include "tcp_sender_message.hh"
#include "udinfo.hh"

/**
 * @brief TCPMessage（仅在 CS144 中使用的概念）用于建模在 TCP 端点之间发送的完整消息，
 * 省略了多路复用信息和校验和。
 */
struct TCPMessage
{
  Ref<TCPSenderMessage> sender {};
  Ref<TCPReceiverMessage> receiver {};
};

/**
 * @brief TCPSegment 表示一个完整的（STD 7 / RFC 9293）TCP 报文段。
 *
 * 它包含一个 TCPMessage 以及 TCP 头部中类似 UDP 的信息。
 */
struct TCPSegment
{
  TCPMessage message {};
  UserDatagramInfo udinfo {};

  void parse( Parser& parser, uint32_t datagram_layer_pseudo_checksum );
  void serialize( Serializer& serializer ) const;

  void compute_checksum( uint32_t datagram_layer_pseudo_checksum );

  static constexpr uint8_t HEADER_LENGTH = 20; /**< 不含选项的 TCP 头部长度 */

  /** @brief 返回人类可读格式的摘要字符串 */
  std::string to_string() const;
};
