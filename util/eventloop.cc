#include "eventloop.hh"
#include "exception.hh"

#include <cstring>
#include <iostream>
#include <sys/socket.h>

using namespace std;

unsigned int EventLoop::FDRule::service_count() const
{
  return direction == Direction::In ? fd.read_count() : fd.write_count();
}

size_t EventLoop::add_category( const string& name )
{
  if ( _rule_categories.size() >= _rule_categories.capacity() ) {
    throw runtime_error( "maximum categories reached" );
  }

  _rule_categories.push_back( { name } );
  return _rule_categories.size() - 1;
}

EventLoop::BasicRule::BasicRule( size_t s_category_id, InterestT s_interest, CallbackT s_callback )
  : category_id( s_category_id ), interest( move( s_interest ) ), callback( move( s_callback ) )
{}

EventLoop::FDRule::FDRule( BasicRule&& base,
                           FileDescriptor&& s_fd,
                           Direction s_direction,
                           CallbackT s_cancel,
                           CallbackT s_error )
  : BasicRule( move( base ) )
  , fd( move( s_fd ) )
  , direction( s_direction )
  , cancel( move( s_cancel ) )
  , error( move( s_error ) )
{}

EventLoop::RuleHandle EventLoop::add_rule( size_t category_id,
                                           FileDescriptor& fd,
                                           Direction direction,
                                           const CallbackT& callback,
                                           const InterestT& interest,
                                           const CallbackT& cancel, // NOLINT(*-easily-swappable-*)
                                           const CallbackT& error )
{
  if ( category_id >= _rule_categories.size() ) {
    throw out_of_range( "bad category_id" );
  }

  _fd_rules.emplace_back( make_shared<FDRule>(
    BasicRule { category_id, interest, callback }, fd.duplicate(), direction, cancel, error ) );

  return RuleHandle { _fd_rules.back() };
}

EventLoop::RuleHandle EventLoop::add_rule( const size_t category_id,
                                           const CallbackT& callback,
                                           const InterestT& interest )
{
  if ( category_id >= _rule_categories.size() ) {
    throw out_of_range( "bad category_id" );
  }

  _non_fd_rules.emplace_back( make_shared<BasicRule>( category_id, interest, callback ) );

  return RuleHandle { _non_fd_rules.back() };
}

void EventLoop::RuleHandle::cancel()
{
  const shared_ptr<BasicRule> rule_shared_ptr = rule_weak_ptr_.lock();
  if ( rule_shared_ptr ) {
    rule_shared_ptr->cancel_requested = true;
  }
}

// NOLINTBEGIN(*-cognitive-complexity)
// NOLINTBEGIN(*-signed-bitwise)
EventLoop::Result EventLoop::wait_next_event( const int timeout_ms )
{
  // 首先处理与文件描述符无关的规则
  {
    for ( auto it = _non_fd_rules.begin(); it != _non_fd_rules.end(); ) {
      auto& this_rule = **it;
      bool rule_fired = false;

      if ( this_rule.cancel_requested ) {
        it = _non_fd_rules.erase( it );
        continue;
      }

      uint8_t iterations = 0;
      while ( this_rule.interest() ) {
        if ( iterations++ >= 128 ) {
          throw runtime_error( "EventLoop: busy wait detected: rule \""
                               + _rule_categories.at( this_rule.category_id ).name + "\" is still interested after "
                               + to_string( iterations ) + " iterations" );
        }

        rule_fired = true;
        this_rule.callback();
      }

      if ( rule_fired ) {
        return Result::Success; /* 每次迭代仅服务一条规则 */
      }

      ++it;
    }
  }

  // 接下来处理与文件描述符相关的规则：轮询所有“感兴趣”的文件描述符
  vector<pollfd> pollfds {};
  pollfds.reserve( _fd_rules.size() );
  bool something_to_poll = false;

  // 为每条规则准备 pollfd
  for ( auto it = _fd_rules.begin(); it != _fd_rules.end(); ) { // 注意：迭代器 it 会在循环体中被删除或递增
    auto& this_rule = **it;

    if ( this_rule.cancel_requested ) {
      //      this_rule.cancel();
      //      如果规则由外部取消，无需调用取消回调，
      //      这样便于取消规则后立即销毁捕获的对象
      it = _fd_rules.erase( it );
      continue;
    }

    if ( this_rule.direction == Direction::In && this_rule.fd.eof() ) {
      // 该规则已到达 EOF，不再进行读取
      this_rule.cancel();
      it = _fd_rules.erase( it );
      continue;
    }

    if ( this_rule.fd.closed() ) {
      this_rule.cancel();
      it = _fd_rules.erase( it );
      continue;
    }

    if ( this_rule.interest() ) {
      pollfds.push_back( { this_rule.fd.fd_num(),
                           static_cast<int16_t>( this_rule.direction == Direction::In ? POLLIN : POLLOUT ),
                           0 } );
      something_to_poll = true;
    } else {
      pollfds.push_back( { this_rule.fd.fd_num(), 0, 0 } ); // 占位项——我们仍需捕获错误事件
    }
    ++it;
  }

  // 若已无任何可轮询项，则退出
  if ( not something_to_poll ) {
    return Result::Exit;
  }

  // 调用 poll——等待直到某个 fd 满足某条规则（可读或可写）
  if ( 0 == CheckSystemCall( "poll", ::poll( pollfds.data(), pollfds.size(), timeout_ms ) ) ) {
    return Result::Timeout;
  }

  // 遍历 poll 的返回结果
  for ( auto [it, idx] = make_pair( _fd_rules.begin(), static_cast<size_t>( 0 ) ); it != _fd_rules.end(); ++idx ) {
    const auto& this_pollfd = pollfds.at( idx );
    auto& this_rule = **it;

    const auto poll_error = static_cast<bool>( this_pollfd.revents & ( POLLERR | POLLNVAL ) );
    if ( poll_error ) {
      /* 检查 fd 是否为套接字 */
      int socket_error = 0;
      socklen_t optlen = sizeof( socket_error );
      const int ret = getsockopt( this_rule.fd.fd_num(), SOL_SOCKET, SO_ERROR, &socket_error, &optlen );
      if ( ret == -1 and errno == ENOTSOCK ) {
        cerr << "error on polled file descriptor for rule \"" << _rule_categories.at( this_rule.category_id ).name
             << "\"\n";
      } else if ( ret == -1 ) {
        throw unix_error( "getsockopt" );
      } else if ( optlen != sizeof( socket_error ) ) {
        throw runtime_error( "unexpected length from getsockopt: " + to_string( optlen ) );
      } else if ( socket_error ) {
        cerr << "error on polled socket for rule \"" << _rule_categories.at( this_rule.category_id ).name
             << "\": " << strerror( socket_error ) << "\n";
      }

      this_rule.error();
      this_rule.cancel();
      it = _fd_rules.erase( it );
      continue;
    }

    const auto poll_ready = static_cast<bool>( this_pollfd.revents & this_pollfd.events );
    const auto poll_hup = static_cast<bool>( this_pollfd.revents & POLLHUP );
    if ( poll_hup && ( ( this_pollfd.events && !poll_ready ) or ( this_rule.direction == Direction::Out ) ) ) {
      // 如果我们请求了状态检测，但唯一发生的事件是挂断（hangup），则该 FD 已失效：
      //   - 若请求的是 POLLIN 且无可读取内容，则今后也不会再有可读内容
      //   - 若请求的是 POLLOUT，则它不会再变为可写
      // 此外，如果规则仅查询 Direction::Out，也认为该 FD 已失效
      this_rule.cancel();
      it = _fd_rules.erase( it );
      continue;
    }

    if ( poll_ready ) {
      // 仅当 revents 包含我们请求的事件时才调用回调
      const auto count_before = this_rule.service_count();
      this_rule.callback();

      if ( count_before == this_rule.service_count() and ( not this_rule.fd.closed() ) and this_rule.interest() ) {
        throw runtime_error( "EventLoop: busy wait detected: rule \""
                             + _rule_categories.at( this_rule.category_id ).name
                             + "\" did not read/write fd and is still interested" );
      }

      return Result::Success; /* 每次迭代仅服务一条规则 */
    }

    ++it; // 执行到此处说明未调用 _fd_rules.erase()
  }

  return Result::Success;
}
// NOLINTEND(*-signed-bitwise)
// NOLINTEND(*-cognitive-complexity)
