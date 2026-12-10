#pragma once

#include "tcp_config.hh"

/**
 * @brief 文件描述符适配器的基础功能
 * @details 更多信息参见 TCPOverIPv4OverTunFdAdapter。
 */
class FdAdapterBase
{
private:
  FdAdapterConfig _cfg {}; /**< 配置值 */
  bool _listen = false;    /**< 所连接的 TCP FSM 是否处于监听状态？ */

protected:
  FdAdapterConfig& config_mutable() { return _cfg; }

public:
  /**
   * @brief 设置监听标志
   * @param[in] l 标志的新值
   */
  void set_listening( const bool l ) { _listen = l; }

  /**
   * @brief 获取监听标志
   * @return FdAdapter 是否正在监听新连接
   */
  bool listening() const { return _listen; }

  /**
   * @brief 获取当前配置
   * @return 常量引用
   */
  const FdAdapterConfig& config() const { return _cfg; }

  /**
   * @brief 获取当前配置（可变）
   * @return 可变引用
   */
  FdAdapterConfig& config_mut() { return _cfg; }

  /** @brief 随时间推移周期性调用 */
  void tick( const size_t unused [[maybe_unused]] ) {}
};
