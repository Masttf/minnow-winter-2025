#pragma once

#include <cstdint>

/**
 * @brief 表示可回绕的 32 位无符号整数（Wrap32）
 *
 * Wrap32 类型具有以下特性：
 * - 从任意“零点”（初始值）开始计数；
 * - 达到 2^32 - 1 后回绕至 0。
 */
class Wrap32
{
public:
  explicit Wrap32( uint32_t raw_value ) : raw_value_( raw_value ) {}

  /** @brief 根据绝对序列号 `n` 和零点 `zero_point` 构造一个 Wrap32 */
  static Wrap32 wrap( uint64_t n, Wrap32 zero_point );

  /**
   * @brief 将当前 Wrap32 解包为最接近给定检查点的绝对序列号
   *
   * 给定零点与检查点（`checkpoint`，即接近期望结果的另一个绝对序列号），
   * 返回能回绕到当前 Wrap32 的绝对序列号。
   *
   * 存在许多绝对序列号都会回绕到同一个 Wrap32，
   * 本方法应返回其中距离 `checkpoint` 最近的那一个。
   *
   * @param[in] zero_point 零点（初始序列号）
   * @param[in] checkpoint 作为参考的绝对序列号检查点
   * @return 最接近 `checkpoint` 且回绕为当前 Wrap32 的绝对序列号
   */
  uint64_t unwrap( Wrap32 zero_point, uint64_t checkpoint ) const;

  Wrap32 operator+( uint32_t n ) const { return Wrap32 { raw_value_ + n }; }
  bool operator==( const Wrap32& other ) const { return raw_value_ == other.raw_value_; }

protected:
  uint32_t raw_value_ {};
};
