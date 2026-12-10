#pragma once

#include <cstdint>
#include <queue>
#include <string>
#include <string_view>

class Reader;
class Writer;

class ByteStream
{
public:
  explicit ByteStream( uint64_t capacity );

  /**
   * @name 辅助函数（已提供），用于访问 ByteStream 的 Reader 和 Writer 接口
   * @{
   */
  Reader& reader();
  const Reader& reader() const;
  Writer& writer();
  const Writer& writer() const;
  /** @} */

  void set_error() { error_ = true; };       /**< 标记字节流发生了错误 */
  bool has_error() const { return error_; }; /**< 查询字节流是否发生过错误 */

protected:
  // 请将所有额外的状态成员添加到此处的 ByteStream 中，而不要添加到 Writer 和 Reader 接口中。
  uint64_t capacity_ { 0 };
  bool error_ { false };
  bool is_closed_ { false };
  std::deque<std::string> buffer {};
  std::string_view front_ {};
  uint64_t num_pushed_ { 0 };
  uint64_t num_poped_ { 0 };
  uint64_t len_ { 0 };
};

class Writer : public ByteStream
{
public:
  void push( std::string data ); /**< 向字节流写入数据，写入量不超过当前可用容量 */
  void close();                  /**< 标记字节流已到达末尾，此后不再写入任何数据 */

  bool is_closed() const;              /**< 查询字节流是否已关闭 */
  uint64_t available_capacity() const; /**< 返回当前可立即写入字节流的字节数 */
  uint64_t bytes_pushed() const;       /**< 返回累计写入字节流的总字节数 */
};

class Reader : public ByteStream
{
public:
  std::string_view peek() const; /**< 查看缓冲区中下一段可读字节 */
  void pop( uint64_t len );      /**< 从缓冲区中移除 `len` 个字节 */

  bool is_finished() const;        /**< 查询字节流是否已结束（已关闭且所有字节均已弹出） */
  uint64_t bytes_buffered() const; /**< 返回当前缓冲中的字节数（已写入但尚未弹出） */
  uint64_t bytes_popped() const;   /**< 返回累计从字节流中弹出的总字节数 */
};

/**
 * @brief 从 ByteStream 的 Reader 读取数据的辅助函数（已提供）
 *
 * 从 `reader` 中查看（peek）并弹出（pop）最多 `max_len` 个字节，写入字符串 `out`。
 */
void read( Reader& reader, uint64_t max_len, std::string& out );
