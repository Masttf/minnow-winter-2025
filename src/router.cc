#include "router.hh"
#include "debug.hh"

#include <iostream>

using namespace std;

/**
 * @brief 添加一条路由规则
 *
 * @param[in] route_prefix 用于与数据报目的地址匹配的“至多 32 位”IPv4 地址前缀
 * @param[in] prefix_length 使该路由生效时，route_prefix 的高位（最高有效位）需要与数据报目的地址对应位匹配的比特数
 * @param[in] next_hop 下一跳的 IP 地址；若该网络直连到路由器则为空（此时下一跳地址应为数据报的最终目的地址）
 * @param[in] interface_num 用于发送该数据报的出站接口索引
 */
void Router::add_route( const uint32_t route_prefix,
                        const uint8_t prefix_length,
                        const optional<Address> next_hop,
                        const size_t interface_num )
{
  cerr << "DEBUG: adding route " << Address::from_ipv4_numeric( route_prefix ).ip() << "/"
       << static_cast<int>( prefix_length ) << " => " << ( next_hop.has_value() ? next_hop->ip() : "(direct)" )
       << " on interface " << interface_num << "\n";

  router_table_.push_back(RouterTableItem{route_prefix, prefix_length, next_hop, interface_num});
}

/** @brief 遍历所有网络接口，将每个收到的数据报路由至合适的出站接口 */
void Router::route()
{
  for (auto x: interfaces_) {
    auto& que = x->datagrams_received();
    while(!que.empty()) {
      InternetDatagram dgram = que.front();
      que.pop();
      if(dgram.header.ttl == 0) {
        continue;
      }
      
      // ttl减1 如果到0在实际网络中应该会发送ICMP包
      dgram.header.ttl--;
      if(dgram.header.ttl == 0) {
        continue;
      }
      
      // 重新计算校验和
      dgram.header.compute_checksum();
      
      size_t res = interfaces_.size();
      uint8_t max_prefix_length_ = 0;
      RouterTableItem ans;
      
      for (auto &y : router_table_) {
        uint32_t mask;
        if (y.prefix_length == 0) {
          mask = 0;
        } else if (y.prefix_length >= 32) {
          mask = 0xFFFFFFFF; 
        } else {
          mask = ~((1ULL << (32 - y.prefix_length)) - 1);
        }
        
        if ((dgram.header.dst & mask) == (y.route_prefix & mask)) {
          if (y.prefix_length >= max_prefix_length_) {
            max_prefix_length_ = y.prefix_length;
            res = y.interface_num;
            ans = y;
          }
        }
      }
      
      // 未匹配
      if (res == interfaces_.size()) {
        continue;
      } else {
        if (ans.next_hop.has_value()) {
          // 发送到下一条
          interface(res)->send_datagram(dgram, ans.next_hop.value());
        } else {
          // 就是本网络
          Address dest_addr = Address::from_ipv4_numeric(dgram.header.dst);
          interface(res)->send_datagram(dgram, dest_addr);
        }
      }
    }
  }
}
