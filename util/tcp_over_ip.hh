#pragma once

#include "fd_adapter.hh"
#include "ipv4_datagram.hh"
#include "tcp_segment.hh"

#include <optional>

/** @brief 将 TCP 报文段转换为序列化 IPv4 数据报的转换器 */
class TCPOverIPv4Adapter : public FdAdapterBase
{
public:
  std::optional<TCPMessage> unwrap_tcp_in_ip( InternetDatagram ip_dgram );

  InternetDatagram wrap_tcp_in_ip( const TCPMessage& msg );
};
