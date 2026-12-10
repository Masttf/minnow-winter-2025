#pragma once

#include "ref.hh"
#include <cstddef>
#include <memory>
#include <vector>

/** @brief 文件描述符的引用计数句柄。 */
class FileDescriptor
{
  /**
   * @brief 内核文件描述符的底层封装句柄。
   *
   * FileDescriptor 对象内部持有一个指向 FDWrapper 的 `std::shared_ptr`。
   */
  class FDWrapper
  {
  public:
    int fd_;                    /**< 内核返回的文件描述符编号。 */
    bool eof_ = false;          /**< 标志位，指示 FDWrapper::fd_ 是否已到达 EOF。 */
    bool closed_ = false;       /**< 标志位，指示 FDWrapper::fd_ 是否已关闭。 */
    bool non_blocking_ = false; /**< 标志位，指示 FDWrapper::fd_ 是否处于非阻塞模式。 */
    unsigned read_count_ = 0;   /**< FDWrapper::fd_ 被读取的次数。 */
    unsigned write_count_ = 0;  /**< FDWrapper::fd_ 被写入的次数。 */

    /** @brief 根据内核返回的文件描述符编号构造 FDWrapper。 */
    explicit FDWrapper( int fd );
    /** @brief 析构时关闭文件描述符。 */
    ~FDWrapper();
    /** @brief 对 FDWrapper::fd_ 调用 [close(2)](@ref man2::close)。 */
    void close();

    template<typename T>
    T CheckSystemCall( std::string_view s_attempt, T return_value ) const;

    /** @brief FDWrapper 不可拷贝也不可移动。 */
    FDWrapper( const FDWrapper& other ) = delete;
    FDWrapper& operator=( const FDWrapper& other ) = delete;
    FDWrapper( FDWrapper&& other ) = delete;
    FDWrapper& operator=( FDWrapper&& other ) = delete;
  };

  /** @brief 指向共享 FDWrapper 的引用计数句柄。 */
  std::shared_ptr<FDWrapper> internal_fd_;

  /** @brief 私有构造函数，用于复制 FileDescriptor（增加引用计数）。 */
  explicit FileDescriptor( std::shared_ptr<FDWrapper> other_shared_ptr );

protected:
  /** @brief 为 read() 分配的缓冲区大小。 */
  static constexpr size_t kReadBufferSize = 16384;

  void set_eof() { internal_fd_->eof_ = true; }
  void register_read() { ++internal_fd_->read_count_; }   /**< 递增读取计数。 */
  void register_write() { ++internal_fd_->write_count_; } /**< 递增写入计数。 */

  template<typename T>
  T CheckSystemCall( std::string_view s_attempt, T return_value ) const;

public:
  /** @brief 根据内核返回的文件描述符编号构造 FileDescriptor。 */
  explicit FileDescriptor( int fd );

  /** @brief 释放 `std::shared_ptr`；当引用计数归零时，FDWrapper 的析构函数会调用 close()。 */
  ~FileDescriptor() = default;

  /** @brief 读取数据到缓冲区中。 */
  void read( std::string& buffer );
  void read( std::vector<std::string>& buffers );

  /**
   * @brief 尝试写入缓冲区数据。
   *
   * @return 实际写入的字节数
   */
  size_t write( std::string_view buffer );
  size_t write( const std::vector<std::string_view>& buffers );
  size_t write( const std::vector<Ref<std::string>>& buffers );

  /** @brief 关闭底层文件描述符。 */
  void close() { internal_fd_->close(); }

  /** @brief 显式复制一个 FileDescriptor，使 FDWrapper 的引用计数加一。 */
  FileDescriptor duplicate() const;

  /** @brief 设置阻塞模式（true）或非阻塞模式（false）。 */
  void set_blocking( bool blocking );

  /** @brief 返回文件大小。 */
  off_t size() const;

  /**
   * @name FDWrapper 访问器
   * @{
   */
  int fd_num() const { return internal_fd_->fd_; }                        /**< 底层文件描述符编号。 */
  bool eof() const { return internal_fd_->eof_; }                         /**< EOF 标志状态。 */
  bool closed() const { return internal_fd_->closed_; }                   /**< 已关闭标志状态。 */
  unsigned int read_count() const { return internal_fd_->read_count_; }   /**< 读取次数。 */
  unsigned int write_count() const { return internal_fd_->write_count_; } /**< 写入次数。 */
  /** @} */

  /**
   * @name 拷贝/移动构造与赋值运算符
   *
   * FileDescriptor 允许移动，但禁止隐式拷贝（参见 duplicate()）。
   * @{
   */
  FileDescriptor( const FileDescriptor& other ) = delete;            /**< 禁止拷贝构造。 */
  FileDescriptor& operator=( const FileDescriptor& other ) = delete; /**< 禁止拷贝赋值。 */
  FileDescriptor( FileDescriptor&& other ) = default;                /**< 允许移动构造。 */
  FileDescriptor& operator=( FileDescriptor&& other ) = default;     /**< 允许移动赋值。 */
  /** @} */
};
