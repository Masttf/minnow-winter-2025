#include "tcp_over_ip.hh"

#include "helpers.hh"
#include "ipv4_datagram.hh"
#include "ipv4_header.hh"

#include <arpa/inet.h>
#include <unistd.h>
#include <utility>

using namespace std;

/**
 * @details 本函数尝试从 IP 数据报的载荷中解析出一个 TCP 报文段。
 *
 * 若解析成功，函数会继续检查收到的报文段是否属于当前连接。
 * 当 TCP 连接已建立时，这意味着需要核对 TCP 头部中的源端口和目的端口是否正确。
 *
 * 若 TCP 连接处于监听状态（即 TCPOverIPv4OverTunFdAdapter::_listen 为 `true`），
 * 且从网络上读到的 TCP 报文段包含 SYN 标志，本函数会清除 `_listen` 标志，
 * 并记录 TCP 头部中的源/目的地址与端口号，用于过滤后续读取的数据报。
 *
 * @return std::optional<TCPSegment>；若报文段无效或与当前连接无关，则为空
 */
optional<TCPMessage> TCPOverIPv4Adapter::unwrap_tcp_in_ip( InternetDatagram ip_dgram )
{
  // 该 IPv4 数据报是否是发给我们的？
  // 注：绑定到地址 "0"（INADDR_ANY）并从实际被访问的地址回复是合法的
  if ( not listening() and ( ip_dgram.header.dst != config().source.ipv4_numeric() ) ) {
    return {};
  }

  // 该 IPv4 数据报是否来自我们的对端？
  if ( not listening() and ( ip_dgram.header.src != config().destination.ipv4_numeric() ) ) {
    return {};
  }

  // 该 IPv4 数据报是否声称其载荷为 TCP 报文段？
  if ( ip_dgram.header.proto != IPv4Header::PROTO_TCP ) {
    return {};
  }

  // 载荷是否为有效的 TCP 报文段？
  TCPSegment tcp_seg;
  if ( not parse( tcp_seg, move( ip_dgram.payload ), ip_dgram.header.pseudo_checksum() ) ) {
    return {};
  }

  // 该 TCP 报文段是否是发给我们的？
  if ( tcp_seg.udinfo.dst_port != config().source.port() ) {
    return {};
  }

  // 是否应将此源地址/端口作为回复目标（并将其目的地址作为我们的源地址）？
  if ( listening() ) {
    if ( tcp_seg.message.sender->SYN and not tcp_seg.message.sender->RST ) {
      config_mutable().source = Address { inet_ntoa( { htobe32( ip_dgram.header.dst ) } ), config().source.port() };
      config_mutable().destination
        = Address { inet_ntoa( { htobe32( ip_dgram.header.src ) } ), tcp_seg.udinfo.src_port };
      set_listening( false );
    } else {
      return {};
    }
  }

  // 该 TCP 报文段是否来自我们的对端？
  if ( tcp_seg.udinfo.src_port != config().destination.port() ) {
    return {};
  }

  return move( tcp_seg.message );
}

/**
 * @brief 接收一个 TCP 报文段，按需设置端口号，并将其封装在 IPv4 数据报中
 * @param[in] msg 待转换的 TCP 报文段
 */
InternetDatagram TCPOverIPv4Adapter::wrap_tcp_in_ip( const TCPMessage& msg )
{
  const size_t payload_size = msg.sender->payload.size();
  TCPSegment seg { .message = { msg.sender.borrow(), msg.receiver.borrow() } };
  // 设置 TCP 报文段中的端口号
  seg.udinfo.src_port = config().source.port();
  seg.udinfo.dst_port = config().destination.port();

  // 创建 InternetDatagram 并设置其地址和长度
  InternetDatagram ip_dgram;
  ip_dgram.header.src = config().source.ipv4_numeric();
  ip_dgram.header.dst = config().destination.ipv4_numeric();
  ip_dgram.header.len = ip_dgram.header.hlen * 4 + 20 /* TCP 头部长度 */ + payload_size;

  // 设置载荷，并使用 IP 头部信息计算 TCP 校验和
  seg.compute_checksum( ip_dgram.header.pseudo_checksum() );
  ip_dgram.header.compute_checksum();
  ip_dgram.payload = serialize( seg );

  return ip_dgram;
}
