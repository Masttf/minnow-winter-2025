#pragma once

#include "file_descriptor.hh"
#include "random.hh"
#include "tcp_config.hh"
#include "tcp_segment.hh"

#include <optional>
#include <random>
#include <utility>

/** @brief 为 FD 适配器添加随机丢包行为的适配器类 */
template<typename AdapterT>
class LossyFdAdapter
{
private:
  /** @brief _should_drop() 使用的快速随机数生成器 */
  std::default_random_engine _rand { get_random_engine() };

  /** @brief 底层 FD 适配器 */
  AdapterT _adapter;

  /**
   * @brief 判断是否应丢弃一次读或写操作
   * @param[in] uplink 为 `true` 时使用上行丢包率，否则使用下行丢包率
   * @return 若应丢弃该报文段则返回 `true`
   */
  bool _should_drop( bool uplink )
  {
    const auto& cfg = _adapter.config();
    const uint16_t loss = uplink ? cfg.loss_rate_up : cfg.loss_rate_dn;
    return loss != 0 && static_cast<uint16_t>( _rand() ) < loss;
  }

public:
  /** @brief 通过返回底层 AdapterT 的文件描述符转换为 FileDescriptor */
  FileDescriptor& fd() { return _adapter.fd(); }

  /** @brief 从适用于 AdapterT 构造函数的 FileDescriptor 构造 */
  explicit LossyFdAdapter( AdapterT&& adapter ) : _adapter( std::move( adapter ) ) {}

  /**
   * @brief 从底层 AdapterT 实例读取数据，并可能随机丢弃读到的数据报
   * @return std::optional<TCPSegment>；若报文段被丢弃或底层 AdapterT 返回空值，则为空
   */
  std::optional<TCPMessage> read()
  {
    auto ret = _adapter.read();
    if ( _should_drop( false ) ) {
      return {};
    }
    return ret;
  }

  /**
   * @brief 向底层 AdapterT 实例写入数据，并可能随机丢弃待写入的数据报
   * @param[in] seg 待写入或丢弃的数据包
   */
  void write( const TCPMessage& seg )
  {
    if ( _should_drop( true ) ) {
      return;
    }
    return _adapter.write( seg );
  }

  /**
   * @name 透传至底层 AdapterT 实例的函数
   * @{
   */

  void set_listening( const bool l ) { _adapter.set_listening( l ); } /**< 透传 FdAdapterBase::set_listening */
  const FdAdapterConfig& config() const { return _adapter.config(); } /**< 透传 FdAdapterBase::config */
  FdAdapterConfig& config_mut() { return _adapter.config_mut(); }     /**< 透传 FdAdapterBase::config_mut */
  void tick( const size_t ms_since_last_tick ) { _adapter.tick( ms_since_last_tick ); }
  /** @} */
};
