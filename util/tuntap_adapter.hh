#pragma once

#include "lossy_fd_adapter.hh"
#include "tcp_over_ip.hh"
#include "tcp_segment.hh"
#include "tun.hh"

#include <optional>
#include <utility>

template<class T>
concept TCPDatagramAdapter = requires( T a, TCPMessage seg ) {
  { a.write( seg ) } -> std::same_as<void>;

  { a.read() } -> std::same_as<std::optional<TCPMessage>>;
};

/** @brief 用于向 TUN 设备读写 IPv4 数据报的 FD 适配器。 */
class TCPOverIPv4OverTunFdAdapter : public TCPOverIPv4Adapter
{
private:
  TunFD _tun;

public:
  /** @brief 从 TunFD 构造。 */
  explicit TCPOverIPv4OverTunFdAdapter( TunFD&& tun ) : _tun( std::move( tun ) ) {}

  /** @brief 尝试读取并解析包含与当前连接相关的 TCP 报文段的 IPv4 数据报。 */
  std::optional<TCPMessage> read();

  /** @brief 将 TCP 报文段封装为 IPv4 数据报并写入 TUN 设备。 */
  void write( const TCPMessage& seg );

  /** @brief 访问底层 TUN 设备。 */
  explicit operator TunFD&() { return _tun; }

  /** @brief 访问底层 TUN 设备。 */
  explicit operator const TunFD&() const { return _tun; }

  /** @brief 访问底层文件描述符。 */
  FileDescriptor& fd() { return _tun; }
};

static_assert( TCPDatagramAdapter<TCPOverIPv4OverTunFdAdapter> );
static_assert( TCPDatagramAdapter<LossyFdAdapter<TCPOverIPv4OverTunFdAdapter>> );
