#pragma once

#include "socket.hh"

/** @brief 将套接字的输入/输出与 stdin/stdout 相互复制，直至结束 */
void bidirectional_stream_copy( Socket& socket, std::string_view peer_name );
