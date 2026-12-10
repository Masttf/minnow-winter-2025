#pragma once

#include <format>
#include <string_view>

/**
 * @brief 输出调试信息
 *
 * `debug` 函数可在任意位置调用，并尝试在最合适的位置打印调试信息。
 * 若当前正在运行测试，调试输出会关联到各个测试步骤，并作为“失败测试”输出的一部分打印；
 * 否则，调试输出将发送到 stderr。
 */
void debug_str( std::string_view message );

template<typename... Args>
// NOLINTNEXTLINE(cppcoreguidelines-missing-std-forward)
void debug( std::format_string<Args...> fmt [[maybe_unused]], Args&&... args [[maybe_unused]] )
{
#ifndef NDEBUG
  debug_str( format( fmt, std::forward<Args>( args )... ) );
#endif
}

void set_debug_handler( void ( *handler )( void*, std::string_view ), void* arg );
void reset_debug_handler();
