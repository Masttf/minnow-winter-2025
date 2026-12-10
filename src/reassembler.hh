#pragma once

#include "byte_stream.hh"
#include <map>

class Reassembler
{
public:
  /** @brief 构造一个写入指定 ByteStream 的 Reassembler */
  explicit Reassembler( ByteStream&& output ) : output_( std::move( output ) ) {}

  /**
   * @brief 插入一段待重组为 ByteStream 的新子串
   *
   * Reassembler 的职责是将带有索引的子串（可能乱序且可能重叠）重新组装回原始 ByteStream。
   * 一旦得知流中的下一个字节，就应立即将其写入输出流（`output`）。
   *
   * 如果收到的字节落在字节流的可用容量范围内，但因更早的字节尚未到达而暂时无法写入，
   * 则应在内部暂存，直到空缺被填补。
   *
   * 对于超出字节流可用容量范围的字节（即即使前面所有空缺都被填补也无法写入的字节），
   * Reassembler 应当将其丢弃。
   *
   * 在写入最后一个字节后，Reassembler 应当关闭该字节流。
   *
   * @param[in] first_index 子串首字节在流中的索引
   * @param[in] data 待插入的子串内容
   * @param[in] is_last_substring 该子串是否表示字节流的末尾
   */
  void insert( uint64_t first_index, std::string data, bool is_last_substring );

  /**
   * @brief 返回 Reassembler 内部当前暂存的字节数
   *
   * @note 此函数仅用于测试，请勿为此添加额外的成员变量。
   */
  uint64_t count_bytes_pending() const;

  /**
   * @name 访问输出字节流的 Reader
   * @{
   */
  Reader& reader() { return output_.reader(); }
  const Reader& reader() const { return output_.reader(); }
  /** @} */

  /** @brief 以只读方式访问输出字节流的 Writer（不允许从外部直接写入） */
  const Writer& writer() const { return output_.writer(); }

  uint64_t available_capacity() const { return output_.writer().available_capacity(); }

private:
  ByteStream output_;
  bool has_last_ { false };
  uint64_t first_unassembled_index_ { 0 };
  uint64_t last_index_ { 0 }; // 最后一个字节的索引位置
  std::map<uint64_t, std::string> buffer {};
};
