#pragma once

#include <cstdint>

/** @brief 表示“用户数据报”信息（UDP，或 TCP 头部中类似 UDP 的部分）的小型结构体。 */

struct UserDatagramInfo
{
  uint16_t src_port;
  uint16_t dst_port;
  uint16_t cksum;
};
