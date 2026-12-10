#include "arp_message.hh"
#include "ethernet_header.hh"
#include "ipv4_datagram.hh"
#include "network_interface_test_harness.hh"

#include <cstdlib>
#include <iostream>
#include <random>

using namespace std;

EthernetAddress random_private_ethernet_address()
{
  EthernetAddress addr;
  for ( auto& byte : addr ) {
    byte = random_device()(); // 使用随机的本地以太网地址
  }
  addr.at( 0 ) |= 0x02; // 最低两个二进制位为 "10" 表示私有以太网地址
  addr.at( 0 ) &= 0xfe;

  return addr;
}

InternetDatagram make_datagram( const string& src_ip, const string& dst_ip ) // NOLINT(*-swappable-*)
{
  InternetDatagram dgram;
  dgram.header.src = Address( src_ip, 0 ).ipv4_numeric();
  dgram.header.dst = Address( dst_ip, 0 ).ipv4_numeric();
  dgram.payload.emplace_back( "hello" );
  dgram.header.len = static_cast<uint64_t>( dgram.header.hlen ) * 4 + dgram.payload.front()->size();
  dgram.header.compute_checksum();
  return dgram;
}

ARPMessage make_arp( const uint16_t opcode,
                     const EthernetAddress sender_ethernet_address,
                     const string& sender_ip_address,
                     const EthernetAddress target_ethernet_address,
                     const string& target_ip_address )
{
  ARPMessage arp;
  arp.opcode = opcode;
  arp.sender_ethernet_address = sender_ethernet_address;
  arp.sender_ip_address = Address( sender_ip_address, 0 ).ipv4_numeric();
  arp.target_ethernet_address = target_ethernet_address;
  arp.target_ip_address = Address( target_ip_address, 0 ).ipv4_numeric();
  return arp;
}

EthernetFrame make_frame( const EthernetAddress& src,
                          const EthernetAddress& dst,
                          const uint16_t type,
                          vector<Ref<string>> payload )
{
  EthernetFrame frame;
  frame.header.src = src;
  frame.header.dst = dst;
  frame.header.type = type;
  frame.payload = move( payload );
  return frame;
}

int main()
{
  try {
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "typical ARP workflow", local_eth, Address( "4.3.2.1", 0 ) };

      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );

      // 发送数据报应触发一次 ARP 请求
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
      const EthernetAddress target_eth = random_private_ethernet_address();

      test.execute( Tick { 800 } );
      test.execute( ExpectNoFrame {} );

      // 收到 ARP 应答后，应发送排队等待的数据报
      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );

      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute( ExpectNoFrame {} );

      // 任何发往本机以太网地址的 IP 应答都应向上层协议栈传递
      const auto reply_datagram = make_datagram( "13.12.11.10", "5.6.7.8" );
      test.execute(
        ReceiveFrame( make_frame( target_eth, local_eth, EthernetHeader::TYPE_IPv4, serialize( reply_datagram ) ),
                      reply_datagram ) );
      test.execute( ExpectNoFrame {} );

      // 发往其他以太网地址（非本机地址）的入站帧应被忽略
      const EthernetAddress another_eth = { 1, 1, 1, 1, 1, 1 };
      test.execute( ReceiveFrame(
        make_frame( target_eth, another_eth, EthernetHeader::TYPE_IPv4, serialize( reply_datagram ) ) ) );
    }

    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress remote_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "reply to ARP request", local_eth, Address( "5.5.5.5", 0 ) };
      test.execute( ReceiveFrame { make_frame(
        remote_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, remote_eth, "10.0.1.1", {}, "7.7.7.7" ) ) ) } );
      test.execute( ExpectNoFrame {} );
      test.execute( ReceiveFrame { make_frame(
        remote_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, remote_eth, "10.0.1.1", {}, "5.5.5.5" ) ) ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        remote_eth,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, local_eth, "5.5.5.5", remote_eth, "10.0.1.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress remote_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "learn from ARP request", local_eth, Address( "5.5.5.5", 0 ) };
      test.execute( ReceiveFrame { make_frame(
        remote_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, remote_eth, "10.0.1.1", {}, "5.5.5.5" ) ) ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        remote_eth,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, local_eth, "5.5.5.5", remote_eth, "10.0.1.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "10.0.1.1", 0 ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "pending mappings last five seconds", local_eth, Address( "1.2.3.4", 0 ) };

      test.execute( SendDatagram { make_datagram( "5.6.7.8", "13.12.11.10" ), Address( "10.0.0.1", 0 ) } );
      test.execute( ExpectFrame {
        make_frame( local_eth,
                    ETHERNET_BROADCAST,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "1.2.3.4", {}, "10.0.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
      test.execute( Tick { 4990 } );
      test.execute( SendDatagram { make_datagram( "17.17.17.17", "18.18.18.18" ), Address( "10.0.0.1", 0 ) } );
      test.execute( ExpectNoFrame {} );
      test.execute( Tick { 20 } );
      // 待解析的映射此时应已过期
      test.execute( SendDatagram { make_datagram( "42.41.40.39", "13.12.11.10" ), Address( "10.0.0.1", 0 ) } );
      test.execute( ExpectFrame {
        make_frame( local_eth,
                    ETHERNET_BROADCAST,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "1.2.3.4", {}, "10.0.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "active mappings last 30 seconds", local_eth, Address( "4.3.2.1", 0 ) };

      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      const auto datagram2 = make_datagram( "5.6.7.8", "13.12.11.11" );
      const auto datagram3 = make_datagram( "5.6.7.8", "13.12.11.12" );
      const auto datagram4 = make_datagram( "5.6.7.8", "13.12.11.13" );
      const auto datagram5 = make_datagram( "5.6.7.8", "13.12.11.14" );

      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      const EthernetAddress target_eth = random_private_ethernet_address();
      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );

      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute( ExpectNoFrame {} );

      // 10 秒后尝试发送 —— 不应生成 ARP 请求
      test.execute( Tick { 10000 } );
      test.execute( SendDatagram { datagram2, Address( "192.168.0.1", 0 ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram2 ) ) } );
      test.execute( ExpectNoFrame {} );

      // 再过 10 秒 —— 不应生成 ARP 请求
      test.execute( Tick { 10000 } );
      test.execute( SendDatagram { datagram3, Address( "192.168.0.1", 0 ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram3 ) ) } );
      test.execute( ExpectNoFrame {} );

      // 再过 11 秒后，需要重新发起 ARP 请求
      test.execute( Tick { 11000 } );
      test.execute( SendDatagram { datagram4, Address( "192.168.0.1", 0 ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 原请求仍在等待中，因此不应生成新的 ARP 消息
      // 测试贡献者：Matt Reed
      test.execute( Tick { 4900 } );
      test.execute( SendDatagram { datagram5, Address( "192.168.0.1", 0 ) } );
      test.execute( ExpectNoFrame {} );

      // 再次收到 ARP 应答
      const EthernetAddress new_target_eth = random_private_ethernet_address();
      test.execute( ReceiveFrame {
        make_frame( new_target_eth,
                    local_eth,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp(
                      ARPMessage::OPCODE_REPLY, new_target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );
      test.execute( ExpectFrame {
        make_frame( local_eth, new_target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram4 ) ) } );
      test.execute( ExpectFrame {
        make_frame( local_eth, new_target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram5 ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress remote_eth1 = random_private_ethernet_address();
      const EthernetAddress remote_eth2 = random_private_ethernet_address();
      NetworkInterfaceTestHarness test {
        "different ARP mappings are independent", local_eth, Address( "10.0.0.1", 0 ) };

      // 第一条 ARP 映射
      test.execute( ReceiveFrame { make_frame(
        remote_eth1,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, remote_eth1, "10.0.0.5", {}, "10.0.0.1" ) ) ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        remote_eth1,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, local_eth, "10.0.0.1", remote_eth1, "10.0.0.5" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      test.execute( Tick { 15000 } );

      // 第二条 ARP 映射
      test.execute( ReceiveFrame { make_frame(
        remote_eth2,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, remote_eth2, "10.0.0.19", {}, "10.0.0.1" ) ) ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        remote_eth2,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, local_eth, "10.0.0.1", remote_eth2, "10.0.0.19" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      test.execute( Tick { 10000 } );

      // 发往第一个目的地的出站数据报
      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "10.0.0.5", 0 ) } );

      // 发往第二个目的地的出站数据报
      const auto datagram2 = make_datagram( "100.99.98.97", "4.10.4.10" );
      test.execute( SendDatagram { datagram2, Address( "10.0.0.19", 0 ) } );

      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth1, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth2, EthernetHeader::TYPE_IPv4, serialize( datagram2 ) ) } );
      test.execute( ExpectNoFrame {} );

      test.execute( Tick { 5010 } );

      // 发往第二个目的地的出站数据报（映射仍然有效）
      const auto datagram3 = make_datagram( "150.140.130.120", "144.144.144.144" );
      test.execute( SendDatagram { datagram3, Address( "10.0.0.19", 0 ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth2, EthernetHeader::TYPE_IPv4, serialize( datagram3 ) ) } );
      test.execute( ExpectNoFrame {} );

      // 发往第一个目的地的出站数据报（映射已过期）
      const auto datagram4 = make_datagram( "244.244.244.244", "3.3.3.3" );
      test.execute( SendDatagram { datagram4, Address( "10.0.0.5", 0 ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "10.0.0.1", {}, "10.0.0.5" ) ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Matthew Harvill
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress target_eth1 = random_private_ethernet_address();
      const EthernetAddress target_eth2 = random_private_ethernet_address();

      NetworkInterfaceTestHarness test {
        "pending datagrams sent to correct dst when ARP replies received out-of-order",
        local_eth,
        Address( "4.3.2.1", 0 ) };

      const auto datagram1 = make_datagram( "5.6.7.8", "13.12.11.10" );
      const auto datagram2 = make_datagram( "5.6.7.8", "13.12.11.11" );

      // 尝试发送 datagram1，但尚不知晓 target_eth1，因此发送 ARP 请求以获取它
      test.execute( SendDatagram { datagram1, Address( "192.168.0.1", 0 ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );

      // 尝试发送 datagram2，但尚不知晓 target_eth2，因此发送 ARP 请求以获取它
      test.execute( SendDatagram { datagram2, Address( "192.168.0.2", 0 ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.2" ) ) ) } );

      // 先收到来自 target_eth2 的 ARP 应答；确保发送的是 datagram2 而不是 datagram1
      test.execute( ReceiveFrame { make_frame(
        target_eth2,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth2, "192.168.0.2", local_eth, "4.3.2.1" ) ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth2, EthernetHeader::TYPE_IPv4, serialize( datagram2 ) ) } );
      test.execute( ExpectNoFrame {} );

      // 接着收到来自 target_eth1 的 ARP 应答，确保发送 datagram1
      test.execute( ReceiveFrame { make_frame(
        target_eth1,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth1, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth1, EthernetHeader::TYPE_IPv4, serialize( datagram1 ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Matthew Harvill
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress target_eth = random_private_ethernet_address();

      NetworkInterfaceTestHarness test {
        "multiple pending datagrams sent when ARP reply received", local_eth, Address( "4.3.2.1", 0 ) };

      const auto datagram1 = make_datagram( "5.6.7.8", "13.12.11.10" );
      const auto datagram2 = make_datagram( "5.6.7.8", "13.12.11.11" );
      const auto datagram3 = make_datagram( "5.6.7.8", "13.12.11.12" );

      // 尝试发送所有数据报，但尚不知晓 target_eth，因此应发送 ARP 请求以获取它
      test.execute( SendDatagram { datagram1, Address( "192.168.0.1", 0 ) } );
      test.execute( SendDatagram { datagram2, Address( "192.168.0.1", 0 ) } );
      test.execute( SendDatagram { datagram3, Address( "192.168.0.1", 0 ) } );

      // 应已发送一次 ARP 请求以获取 target_eth
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 接着收到来自 target_eth 的 ARP 应答，并确保随后发送所有排队的数据报
      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram1 ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram2 ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram3 ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Tanmay Garg
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress remote_eth = random_private_ethernet_address();
      const auto datagram1 = make_datagram( "5.6.7.8", "13.12.11.10" );
      const auto datagram2 = make_datagram( "5.6.7.8", "13.12.11.11" );

      NetworkInterfaceTestHarness test {
        "update timestamp for ARP mapping if in map already", local_eth, Address( "100.5.100.5", 0 ) };

      // 收到 ARP 请求
      test.execute( ReceiveFrame { make_frame(
        remote_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, remote_eth, "144.144.144.144", {}, "100.5.100.5" ) ) ) } );

      // 发送未能送达目的地的 ARP 应答
      test.execute( ExpectFrame {
        make_frame( local_eth,
                    remote_eth,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp(
                      ARPMessage::OPCODE_REPLY, local_eth, "100.5.100.5", remote_eth, "144.144.144.144" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 经过略超过 5 秒
      test.execute( Tick { 5001 } );

      // 再次收到相同的 ARP 请求并更新映射时间戳
      test.execute( ReceiveFrame { make_frame(
        remote_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, remote_eth, "144.144.144.144", {}, "100.5.100.5" ) ) ) } );

      // 再次发送相同的 ARP 应答
      test.execute( ExpectFrame {
        make_frame( local_eth,
                    remote_eth,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp(
                      ARPMessage::OPCODE_REPLY, local_eth, "100.5.100.5", remote_eth, "144.144.144.144" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 经过 25 秒
      test.execute( Tick { 25000 } );

      // 预期映射尚未过期（距更新时间戳已过去 25 秒）
      test.execute( SendDatagram { datagram1, Address( "144.144.144.144", 0 ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth, EthernetHeader::TYPE_IPv4, serialize( datagram1 ) ) } );
      test.execute( ExpectNoFrame {} );

      // 经过略超过 5 秒
      test.execute( Tick { 5001 } );

      // 预期映射此时已过期（距更新时间戳已过去 30.001 秒）
      test.execute( SendDatagram { datagram2, Address( "144.144.144.144", 0 ) } );
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "100.5.100.5", {}, "144.144.144.144" ) ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Josselin Somerville Roberts
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test {
        "Two datagrams sent before ARP response", local_eth, Address( "4.3.2.1", 0 ) };

      // 发送第一个数据报
      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );

      // 发送数据报应触发一次 ARP 请求
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
      const EthernetAddress target_eth = random_private_ethernet_address();

      // 再次发送一个数据报
      // 这不应触发新的 ARP 请求
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );
      test.execute( ExpectNoFrame {} );

      // 收到 ARP 应答后，应发送排队等待的数据报
      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );

      // 应收到两个排队等待的数据报
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Josselin Somerville Roberts
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test {
        "Pending datagrams dropped when pending request expires", local_eth, Address( "4.3.2.1", 0 ) };

      // 发送第一个数据报
      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );

      // 发送数据报应触发一次 ARP 请求
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
      const EthernetAddress target_eth = random_private_ethernet_address();

      // 延迟一段时间后再发送另一个数据报
      test.execute( Tick { 5100 } );
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );

      // 发送数据报应触发一次新的 ARP 请求
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 收到 ARP 应答后，应发送排队等待的数据报
      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );

      // 应只收到第二个排队等待的数据报
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Shiva Khanna Yamamoto
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test {
        "ARP replies trigger correct Ethernet frame", local_eth, Address( "5.5.5.5", 0 ) };

      int dst_suffix = 1;
      int dst_suffix_2 = 1;
      int dst_suffix_3 = 1;

      for ( int i = 0; i < 50; i++ ) {
        // 调用 send_datagram，预期触发两次 ARP 请求
        const auto datagram_1 = make_datagram( "5.6.7.8", "14.12.11." + to_string( dst_suffix_2 ) );
        const auto datagram_2 = make_datagram( "5.6.7.8", "14.12.11." + to_string( dst_suffix_2 + 1 ) );
        test.execute( SendDatagram { datagram_1, Address( "192.168.0." + to_string( dst_suffix_3 ), 0 ) } );
        test.execute( SendDatagram { datagram_2, Address( "192.168.0." + to_string( dst_suffix_3 + 1 ), 0 ) } );
        test.execute(
          ExpectFrame { make_frame( local_eth,
                                    ETHERNET_BROADCAST,
                                    EthernetHeader::TYPE_ARP,
                                    serialize( make_arp( ARPMessage::OPCODE_REQUEST,
                                                         local_eth,
                                                         "5.5.5.5",
                                                         {},
                                                         "192.168.0." + to_string( dst_suffix_3 ) ) ) ) } );
        test.execute(
          ExpectFrame { make_frame( local_eth,
                                    ETHERNET_BROADCAST,
                                    EthernetHeader::TYPE_ARP,
                                    serialize( make_arp( ARPMessage::OPCODE_REQUEST,
                                                         local_eth,
                                                         "5.5.5.5",
                                                         {},
                                                         "192.168.0." + to_string( dst_suffix_3 + 1 ) ) ) ) } );

        // 调用一次 recv_frame，预期在收到唯一一次 ARP 应答后发送对应的以太网帧
        const EthernetAddress target_eth = random_private_ethernet_address();
        test.execute( ReceiveFrame { make_frame( target_eth,
                                                 local_eth,
                                                 EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
                                                 serialize( make_arp( ARPMessage::OPCODE_REPLY,
                                                                      target_eth,
                                                                      "192.168.0." + to_string( dst_suffix_3 + 1 ),
                                                                      local_eth,
                                                                      "5.5.5.5" ) ) ) } );
        test.execute(
          ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram_2 ) ) } );
        test.execute( ExpectNoFrame {} );

        // 更改目的地址
        dst_suffix = dst_suffix + 2;
        dst_suffix_2 = dst_suffix_2 + 2;
        dst_suffix_3 = dst_suffix_3 + 2;
      }
    }
    // 测试贡献者：Raymond Llata / Aditi Bhaskar
    try {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "Test OPTION I: learning mapping from an ARP request results in releasing "
                                         "datagram queue (option with ARP reply sent first)",
                                         local_eth,
                                         Address( "4.3.2.1", 0 ) };

      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );

      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
      const EthernetAddress target_eth = random_private_ethernet_address();

      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );
      test.execute( ExpectNoFrame {} );

      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, target_eth, "192.168.0.1", {}, "4.3.2.1" ) ) ) } );

      test.execute( ExpectFrame { make_frame(
        local_eth,
        target_eth,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, local_eth, "4.3.2.1", target_eth, "192.168.0.1" ) ) ) } );

      // 应收到两个排队等待的数据报
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );

      test.execute( ExpectNoFrame {} );
    } catch ( const exception& e ) {
      // 也允许另一种顺序（在发送 ARP 应答之前先冲刷排队的数据报）
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "Test OPTION II: learning mapping from an ARP request results in "
                                         "releasing datagram queue (option with datagrams sent first)",
                                         local_eth,
                                         Address( "4.3.2.1", 0 ) };

      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );

      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );
      const EthernetAddress target_eth = random_private_ethernet_address();

      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );
      test.execute( ExpectNoFrame {} );

      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP, // NOLINTNEXTLINE(*-suspicious-*)
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, target_eth, "192.168.0.1", {}, "4.3.2.1" ) ) ) } );

      // 应收到两个排队等待的数据报
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );

      test.execute( ExpectFrame { make_frame(
        local_eth,
        target_eth,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, local_eth, "4.3.2.1", target_eth, "192.168.0.1" ) ) ) } );

      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Adam Lambert
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test {
        "Learn from broadcast ARP request not for our IP", local_eth, Address( "5.5.5.5", 0 ) };

      // 向未映射的地址发送数据报。
      const auto queued_dgram = make_datagram( "5.5.5.5", "111.222.33.44" );
      test.execute( SendDatagram { queued_dgram, Address( "10.0.1.2", 0 ) } );
      // 预期发出一次 ARP 请求。
      test.execute( ExpectFrame {
        make_frame( local_eth,
                    ETHERNET_BROADCAST,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "5.5.5.5", {}, "10.0.1.2" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 收到一条目标非本机 IP 的 ARP 请求，其中包含我们需要学习的映射。
      const EthernetAddress remote_eth = random_private_ethernet_address();
      ARPMessage request_for_someone_else
        = make_arp( ARPMessage::OPCODE_REQUEST, remote_eth, "10.0.1.2", {}, "10.0.1.3" );
      test.execute( ReceiveFrame { make_frame(
        remote_eth, ETHERNET_BROADCAST, EthernetHeader::TYPE_ARP, serialize( request_for_someone_else ) ) } );

      // 预期排队等待的数据报会被发送。
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth, EthernetHeader::TYPE_IPv4, serialize( queued_dgram ) ) } );
      test.execute( ExpectNoFrame {} );

      // 向该 ARP 请求中的 IP 发送数据报。
      const auto dgram = make_datagram( "5.5.5.5", "99.99.99.99" );
      test.execute( SendDatagram { dgram, Address( "10.0.1.2", 0 ) } );

      // 预期此时仍保留已学习的映射。
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth, EthernetHeader::TYPE_IPv4, serialize( dgram ) ) } );

      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：Adam Lambert
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "Learn from broadcast ARP reply", local_eth, Address( "5.5.5.5", 0 ) };

      // 向未映射的地址发送数据报。
      const auto queued_dgram = make_datagram( "5.5.5.5", "111.222.33.44" );
      test.execute( SendDatagram { queued_dgram, Address( "10.0.1.2", 0 ) } );
      // 预期发出一次 ARP 请求。
      test.execute( ExpectFrame {
        make_frame( local_eth,
                    ETHERNET_BROADCAST,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "5.5.5.5", {}, "10.0.1.2" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 收到一条目标非本机 IP 的 ARP 应答，其中包含我们需要学习的映射。
      const EthernetAddress remote_eth = random_private_ethernet_address();
      ARPMessage reply_for_someone_else
        = make_arp( ARPMessage::OPCODE_REPLY, remote_eth, "10.0.1.2", local_eth, "10.0.1.3" );
      test.execute( ReceiveFrame { make_frame(
        remote_eth, ETHERNET_BROADCAST, EthernetHeader::TYPE_ARP, serialize( reply_for_someone_else ) ) } );

      // 预期排队等待的数据报会被发送。
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth, EthernetHeader::TYPE_IPv4, serialize( queued_dgram ) ) } );
      test.execute( ExpectNoFrame {} );

      // 向该 ARP 应答中的 IP 发送数据报。
      const auto dgram = make_datagram( "5.5.5.5", "99.99.99.99" );
      test.execute( SendDatagram { dgram, Address( "10.0.1.2", 0 ) } );

      // 预期此时仍保留已学习的映射。
      test.execute(
        ExpectFrame { make_frame( local_eth, remote_eth, EthernetHeader::TYPE_IPv4, serialize( dgram ) ) } );

      test.execute( ExpectNoFrame {} );
    }

    // 测试贡献者：navgup
    {
      const EthernetAddress eth_a = random_private_ethernet_address();
      NetworkInterfaceTestHarness test {
        "IP->Ethernet associations learned from ARP requests and replies both last for 30 seconds",
        eth_a,
        Address( "4.3.2.1", 0 ) };

      // 创建网络接口 B：Eth = B，IP = 192.168.0.1
      const EthernetAddress eth_b = random_private_ethernet_address();
      const Address ip_b = Address( "192.168.0.1", 0 );

      // 在 t = 0s 时，A 向 B 的 IP 发送 ARP 请求
      test.execute( SendDatagram { make_datagram( "4.3.2.1", "192.168.0.1" ), ip_b } );
      test.execute( ExpectFrame {
        make_frame( eth_a,
                    ETHERNET_BROADCAST,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp( ARPMessage::OPCODE_REQUEST, eth_a, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 在 t = 10s 时，A 收到来自 B 的 ARP 应答
      // B 记录的 A 的映射初始时间为 t = 0s（从 ARP 请求中学得）
      // A 记录的 B 的映射初始时间为 t = 10s（从 ARP 应答中学得）
      test.execute( Tick { 10000 } );
      test.execute( ReceiveFrame {
        make_frame( eth_b,
                    eth_a,
                    EthernetHeader::TYPE_ARP,
                    serialize( make_arp( ARPMessage::OPCODE_REPLY, eth_b, "192.168.0.1", eth_a, "4.3.2.1" ) ) ) } );
      test.execute( ExpectNoFrame {} );

      // 在 t = 35s 时，A 向 B 发送一个 IPv4 数据报
      test.execute( Tick { 25000 } );
      const auto datagram = make_datagram( "4.3.2.1", "192.168.0.1" );
      test.execute( SendDatagram { datagram, ip_b } );
      // 如果 A 在收到应答时记录了 B 的映射，则测试通过
      // 如果 A 使用了默认值 t = 0（例如）且未更新，则测试失败
      test.execute( ExpectFrame { make_frame( eth_a, eth_b, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );
      test.execute( ExpectNoFrame {} );
    }

    {
      // 测试贡献者：Aditi Bhaskar (aditijb@cs.stanford.edu)
      // 目的：此用例测试收到从未请求过的 ARP 应答时的行为。

      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress remote_eth = random_private_ethernet_address();
      NetworkInterfaceTestHarness test { "unrequested ARP reply", local_eth, Address( "5.5.5.5", 0 ) };

      // 首先，10.0.1.1 向本机 5.5.5.5 发送包含其以太网地址的 ARP 应答
      test.execute( ReceiveFrame { make_frame(
        remote_eth,
        local_eth,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, remote_eth, "10.0.1.1", local_eth, "5.5.5.5" ) ) ) } );

      test.execute( ExpectNoFrame {} );

      // 随后发送的数据报不会导致 NetworkInterface 崩溃
      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );
      test.execute( SendDatagram { datagram, Address( "10.0.1.1", 0 ) } );
    }

    // 测试贡献者：Lara Franciulli
    {
      const EthernetAddress local_eth = random_private_ethernet_address();
      const EthernetAddress target_eth = random_private_ethernet_address();

      NetworkInterfaceTestHarness test {
        "NetworkInterface sends pending datagrams exactly once", local_eth, Address( "4.3.2.1", 0 ) };

      const auto datagram = make_datagram( "5.6.7.8", "13.12.11.10" );

      // 在尚不知晓 next_hop 的 EthernetAddress 时发送数据报，从而触发 ARP 请求
      test.execute( SendDatagram { datagram, Address( "192.168.0.1", 0 ) } );

      // 预期发出 ARP 请求
      test.execute( ExpectFrame { make_frame(
        local_eth,
        ETHERNET_BROADCAST,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REQUEST, local_eth, "4.3.2.1", {}, "192.168.0.1" ) ) ) } );

      // 收到包含对应 EthernetAddress 的 ARP 应答
      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );

      // 此时应发送排队等待的数据报
      test.execute(
        ExpectFrame { make_frame( local_eth, target_eth, EthernetHeader::TYPE_IPv4, serialize( datagram ) ) } );

      // 再次收到同一 EthernetAddress 的 ARP 应答
      test.execute( ReceiveFrame { make_frame(
        target_eth,
        local_eth,
        EthernetHeader::TYPE_ARP,
        serialize( make_arp( ARPMessage::OPCODE_REPLY, target_eth, "192.168.0.1", local_eth, "4.3.2.1" ) ) ) } );

      // 该 EthernetAddress 下已无排队等待的数据报，因此不应产生出站帧
      test.execute( ExpectNoFrame {} );
    }
  } catch ( const exception& e ) {
    cerr << e.what() << "\n";
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
