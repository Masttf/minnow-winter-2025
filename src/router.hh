#pragma once

#include "exception.hh"
#include "network_interface.hh"

#include <optional>

/**
 * @brief 拥有多个网络接口并在它们之间执行最长前缀匹配路由的路由器
 */
class Router
{
public:
  /**
   * @brief 向路由器添加一个网络接口
   *
   * @param[in] interface 已构造好的网络接口
   * @return 该接口添加到路由器后的索引
   */
  size_t add_interface( std::shared_ptr<NetworkInterface> interface )
  {
    interfaces_.push_back( notnull( "add_interface", std::move( interface ) ) );
    return interfaces_.size() - 1;
  }

  /** @brief 按索引访问网络接口 */
  std::shared_ptr<NetworkInterface> interface( const size_t N ) { return interfaces_.at( N ); }

  /** @brief 添加一条路由（转发规则） */
  void add_route( uint32_t route_prefix,
                  uint8_t prefix_length,
                  std::optional<Address> next_hop,
                  size_t interface_num );

  /** @brief 在各网络接口之间路由数据包 */
  void route();

private:
  struct RouterTableItem {
    uint32_t route_prefix;
    uint8_t prefix_length;
    std::optional<Address> next_hop;
    size_t interface_num;
  };
  /** @brief 路由器拥有的网络接口集合 */
  std::vector<std::shared_ptr<NetworkInterface>> interfaces_ {};
  std::vector<RouterTableItem> router_table_ {};
};
