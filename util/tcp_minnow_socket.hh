#pragma once

#include "eventloop.hh"
#include "file_descriptor.hh"
#include "socket.hh"
#include "tcp_config.hh"
#include "tcp_peer.hh"
#include "tuntap_adapter.hh"

#include <atomic>
#include <cstdint>
#include <optional>
#include <thread>

/** @brief 对 TCPPeer 的多线程封装，提供类似 Unix 套接字 API 的接口。 */
template<TCPDatagramAdapter AdaptT>
class TCPMinnowSocket : public LocalStreamSocket
{
public:
  /** @brief 使用供 TCPPeer 线程读写数据报的接口进行构造。 */
  explicit TCPMinnowSocket( AdaptT&& datagram_interface );

  /**
   * @brief 关闭套接字，并等待 TCPPeer 结束。
   *
   * @note 建议仅在套接字已到达 EOF 时调用此函数，否则可能会无限期等待对端关闭 TCP 连接。
   */
  void wait_until_closed();

  /** @brief 使用指定配置发起连接；阻塞直至连接成功或失败。 */
  void connect( const TCPConfig& c_tcp, const FdAdapterConfig& c_ad );

  /** @brief 使用指定配置监听并接受连接；阻塞直至接受成功或失败。 */
  void listen_and_accept( const TCPConfig& c_tcp, const FdAdapterConfig& c_ad );

  /** @brief 当已连接的套接字析构时，将发送一个 RST。 */
  ~TCPMinnowSocket();

  /**
   * @name 禁用拷贝与移动
   * 由于该对象同时由两个线程使用，因此无法安全地移动或拷贝。
   * @{
   */
  TCPMinnowSocket( const TCPMinnowSocket& ) = delete;
  TCPMinnowSocket( TCPMinnowSocket&& ) = delete;
  TCPMinnowSocket& operator=( const TCPMinnowSocket& ) = delete;
  TCPMinnowSocket& operator=( TCPMinnowSocket&& ) = delete;
  /** @} */

  /**
   * @name 删除不适用的父类方法
   * 父类 Socket 的部分方法在 TCP 套接字上无法按预期工作，因此将其删除。
   * @{
   */
  void bind( const Address& address ) = delete;
  Address local_address() const = delete;
  void set_reuseaddr() = delete;
  /** @} */

  /** @brief 从底层数据报适配器返回对端地址。 */
  const Address& peer_address() const { return _datagram_adapter.config().destination; }

protected:
  /** @brief 指向底层数据报套接字（例如 UDP 或 IP）的适配器。 */
  AdaptT _datagram_adapter;

private:
  /** @brief 用于所有者线程与 TCP 线程之间读写的流套接字。 */
  LocalStreamSocket _thread_data;

  /** @brief 初始化 TCPPeer 与事件循环。 */
  void _initialize_TCP( const TCPConfig& config );

  /** @brief TCP 状态机。 */
  std::optional<TCPPeer> _tcp {};

  /** @brief 处理所有事件（新入站数据报、新出站字节、新入站字节）的 EventLoop。 */
  EventLoop _eventloop {};

  /** @brief 在指定条件为真时持续处理事件。 */
  void _tcp_loop( const std::function<bool()>& condition );

  /** @brief TCPPeer 线程的主循环。 */
  void _tcp_main();

  /** @brief TCPPeer 线程的句柄；所有者线程在析构函数中调用 join()。 */
  std::thread _tcp_thread {};

  /** @brief 从套接字对构造 LocalStreamSocket 文件描述符并初始化事件循环。 */
  TCPMinnowSocket( std::pair<FileDescriptor, FileDescriptor> data_socket_pair, AdaptT&& datagram_interface );

  std::atomic_bool _abort { false }; /**< 所有者用于强制关闭 TCPPeer 线程的标志。 */

  bool _inbound_shutdown { false }; /**< TCPMinnowSocket 是否已关闭通向所有者的入站数据流。 */

  bool _outbound_shutdown { false }; /**< 所有者是否已关闭通向 TCP 连接的出站数据流。 */

  bool _fully_acked { false }; /**< 出站数据是否已全部被对端确认。 */
};

using TCPOverIPv4MinnowSocket = TCPMinnowSocket<TCPOverIPv4OverTunFdAdapter>;
using LossyTCPOverIPv4MinnowSocket = TCPMinnowSocket<LossyFdAdapter<TCPOverIPv4OverTunFdAdapter>>;

/**
 * @class TCPMinnowSocket
 * 该类涉及两个线程的同时运行。
 *
 * 其一是“所有者”（前台）线程，它与该类的交互方式与使用 TCPSocket 基本一致：发起连接或监听、
 * 读写可靠数据流等。只有所有者线程会调用该类的公有方法。
 *
 * 其二是“TCPPeer”线程，它负责执行内核为 TCPSocket 所做的后台工作：从网络读取并解析数据报、
 * 过滤与当前连接无关的报文段等。
 *
 * TCPMinnowSocket 与 TCPSocket 接口之间存在若干显著差异：
 *
 * - 一个 TCPMinnowSocket 仅能接受单个连接
 * - listen_and_accept() 是阻塞调用，同时承担 [listen(2)](@ref man2::listen)
 *   和 [accept(2)](@ref man2::accept) 的职责
 * - 若 TCPMinnowSocket 在 TCP 连接仍处于打开状态时被析构，该连接将立即通过发送 RST 终止
 *   （调用 `wait_until_closed` 可避免此情况）
 */

/** @brief 使 TCPOverIPv4MinnowSocket 的行为更接近内核 TCPSocket 的辅助类。 */
class CS144TCPSocket : public TCPOverIPv4MinnowSocket
{
public:
  CS144TCPSocket() : TCPOverIPv4MinnowSocket( TCPOverIPv4OverTunFdAdapter { TunFD { "tun144" } } ) {}
  void connect( const Address& address )
  {
    TCPConfig tcp_config;
    tcp_config.rt_timeout = 100;

    FdAdapterConfig multiplexer_config;
    multiplexer_config.source
      = { "169.254.144.9", std::to_string( static_cast<uint16_t>( std::random_device()() ) ) };
    multiplexer_config.destination = address;

    TCPOverIPv4MinnowSocket::connect( tcp_config, multiplexer_config );
  }
};
