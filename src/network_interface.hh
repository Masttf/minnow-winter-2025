#pragma once

#include "address.hh"
#include "ethernet_frame.hh"
#include "ipv4_datagram.hh"

#include <memory>
#include <queue>
#include <unordered_map>

/**
 * @brief 连接 IP（网际层或网络层）与以太网（网络接入层或链路层）的网络接口
 *
 * 该模块是 TCP/IP 协议栈的最底层（用于连接 IP 与下层网络协议，例如以太网）。
 * 同时，该模块也会作为路由器的组成部分被复用：路由器通常拥有多个网络接口，
 * 路由器的职责是在这些不同接口之间路由网际数据报。
 *
 * 网络接口将来自“上层用户”（如 TCP/IP 协议栈或路由器）的数据报封装为以太网帧。
 * 为了填写以太网目的地址，它会查询每个数据报下一跳 IP 对应的以太网地址，
 * 并通过 [地址解析协议（ARP）](@ref rfc::rfc826) 发起请求。
 * 在反方向上，网络接口接收以太网帧，检查其是否发往本接口，若是，则根据其类型处理载荷：
 * 若为 IPv4 数据报，则将其向上递交给协议栈；若为 ARP 请求或回复，则处理该帧并根据需要学习映射或发送回复。
 */
class NetworkInterface
{
public:
  /** @brief NetworkInterface 用于发送以太网帧的物理输出端口抽象 */
  class OutputPort
  {
  public:
    virtual void transmit( const NetworkInterface& sender, const EthernetFrame& frame ) = 0;
    virtual ~OutputPort() = default;
  };

  /** @brief 使用给定的以太网（网络接入层）地址和 IP（网际层）地址构造网络接口 */
  NetworkInterface( std::string_view name,
                    std::shared_ptr<OutputPort> port,
                    const EthernetAddress& ethernet_address,
                    const Address& ip_address );

  /**
   * @brief 发送封装在以太网帧中的网际数据报（若已知以太网目的地址）
   *
   * 需要使用 [ARP](@ref rfc::rfc826) 查询下一跳的以太网目的地址。
   * 发送操作通过对帧调用 `transmit()` 成员函数完成。
   */
  void send_datagram( const InternetDatagram& dgram, const Address& next_hop );

  /**
   * @brief 接收以太网帧并作出相应处理
   *
   * - 若类型为 IPv4，将数据报推入 datagrams_in 队列。
   * - 若类型为 ARP 请求，从“sender”字段学习映射并发送 ARP 回复。
   * - 若类型为 ARP 回复，从“sender”字段学习映射。
   */
  void recv_frame( EthernetFrame frame );

  /** @brief 随时间推移定期调用 */
  void tick( size_t ms_since_last_tick );

  // 访问器
  const std::string& name() const { return name_; }
  const OutputPort& output() const { return *port_; }
  OutputPort& output() { return *port_; }
  std::queue<InternetDatagram>& datagrams_received() { return datagrams_received_; }

private:
  /** @brief 接口的可读名称 */
  std::string name_;

  /** @brief 物理输出端口（以及使用该端口发送以太网帧的辅助函数 `transmit`） */
  std::shared_ptr<OutputPort> port_;
  void transmit( const EthernetFrame& frame ) const { port_->transmit( *this, frame ); }

  /** @brief 接口的以太网地址（又称硬件地址、网络接入层地址或链路层地址） */
  EthernetAddress ethernet_address_;

  /** @brief 接口的 IP 地址（又称网际层地址或网络层地址） */
  Address ip_address_;

  /** @brief 已接收的数据报队列 */
  std::queue<InternetDatagram> datagrams_received_ {};
  
  // ip 映射MAC和时间
  std::unordered_map<uint32_t, std::pair<EthernetAddress, uint64_t>> arp_table_ {};
  
  std::unordered_map<uint32_t, std::pair<std::vector<InternetDatagram>, uint64_t>> waited_dgram_ {};
  
  // 30s
  constexpr static uint64_t ip_overtime_ = 30 * 1000;
  constexpr static uint64_t wait_overtime_ = 5000;

  EthernetFrame make_eth_frame_for_ip(EthernetAddress dst, const InternetDatagram& dgram);
};
