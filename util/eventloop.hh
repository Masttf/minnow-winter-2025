#pragma once

#include <functional>
#include <list>
#include <memory>
#include <poll.h>

#include "file_descriptor.hh"

/** @brief 等待文件描述符上的事件并执行对应的回调。 */
class EventLoop
{
public:
  /** @brief 表示对被轮询 FD 的读（In）或写（Out）事件的关注。 */
  enum class Direction : bool
  {
    In, /**< 当 Rule::fd 可读时触发回调。 */
    Out /**< 当 Rule::fd 可写时触发回调。 */
  };

private:
  using CallbackT = std::function<void( void )>;
  using InterestT = std::function<bool( void )>;

  struct RuleCategory
  {
    std::string name;
  };

  struct BasicRule
  {
    size_t category_id;
    InterestT interest;
    CallbackT callback;
    bool cancel_requested {};

    BasicRule( size_t s_category_id, InterestT s_interest, CallbackT s_callback );
  };

  struct FDRule : public BasicRule
  {
    FileDescriptor fd;   /**< 用于监视活动的文件描述符。 */
    Direction direction; /**< Direction::In 表示从 fd 读取，Direction::Out 表示向 fd 写入。 */
    CallbackT cancel;    /**< 规则被取消时调用的回调（例如遇到 EOF 或挂断时）。 */
    CallbackT error;     /**< 在取消前 fd 发生错误时调用的回调。 */

    FDRule( BasicRule&& base, FileDescriptor&& s_fd, Direction s_direction, CallbackT s_cancel, CallbackT s_error );

    /**
     * @brief 返回 fd 已被读取或写入的次数，具体取决于 Rule::direction 的值。
     *
     * @details 此函数由 EventLoop 内部使用，通常无需手动调用。
     */
    unsigned int service_count() const;
  };

  std::vector<RuleCategory> _rule_categories {};
  std::list<std::shared_ptr<FDRule>> _fd_rules {};
  std::list<std::shared_ptr<BasicRule>> _non_fd_rules {};

public:
  EventLoop() { _rule_categories.reserve( 64 ); }

  /** @brief 每次调用 EventLoop::wait_next_event 的返回值。 */
  enum class Result : uint8_t
  {
    Success, /**< 至少有一条规则被触发。 */
    Timeout, /**< 超时前没有任何规则被触发。 */
    Exit     /**< 所有规则均已取消或不再关注任何事件；不应再调用 EventLoop::wait_next_event。 */
  };

  size_t add_category( const std::string& name );

  class RuleHandle
  {
    std::weak_ptr<BasicRule> rule_weak_ptr_;

  public:
    template<class RuleType>
    explicit RuleHandle( const std::shared_ptr<RuleType> x ) : rule_weak_ptr_( x )
    {}

    void cancel();
  };

  RuleHandle add_rule(
    size_t category_id,
    FileDescriptor& fd,
    Direction direction,
    const CallbackT& callback,
    const InterestT& interest = [] { return true; },
    const CallbackT& cancel = [] {},
    const CallbackT& error = [] {} );

  RuleHandle
  add_rule( size_t category_id, const CallbackT& callback, const InterestT& interest = [] { return true; } );

  /** @brief 调用 [poll(2)](@ref man2::poll)，然后为每个就绪的 fd 执行回调。 */
  Result wait_next_event( int timeout_ms );

  /** @brief 同时添加类别和规则的便捷函数。 */
  template<typename... Targs>
  auto add_rule( const std::string& name, Targs&&... Fargs )
  {
    return add_rule( add_category( name ), std::forward<Targs>( Fargs )... );
  }
};

using Direction = EventLoop::Direction;
