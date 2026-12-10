#include "tuntap_adapter.hh"
#include "helpers.hh"

using namespace std;

optional<TCPMessage> TCPOverIPv4OverTunFdAdapter::read()
{
  vector<string> strs( 3 );
  strs[0].resize( IPv4Header::LENGTH );
  strs[1].resize( TCPSegment::HEADER_LENGTH );
  _tun.read( strs );

  InternetDatagram ip_dgram;
  if ( parse( ip_dgram, move( strs ) ) ) {
    return unwrap_tcp_in_ip( move( ip_dgram ) );
  }
  return {};
}

void TCPOverIPv4OverTunFdAdapter::write( const TCPMessage& seg )
{
  _tun.write( serialize( wrap_tcp_in_ip( seg ) ) );
}

/** @brief 为 TCPOverIPv4OverTunFdAdapter 显式实例化 LossyFdAdapter。 */
template class LossyFdAdapter<TCPOverIPv4OverTunFdAdapter>;
