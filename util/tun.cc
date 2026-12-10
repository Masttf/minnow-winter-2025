#include "tun.hh"
#include "exception.hh"

#include <cstring>
#include <fcntl.h>
#include <linux/if.h>
#include <linux/if_tun.h>
#include <sys/ioctl.h>

static constexpr const char* CLONEDEV = "/dev/net/tun";

using namespace std;

/**
 * @param[in] devname TUN 或 TAP 设备的名称（在创建设备时指定）。
 * @param[in] is_tun 为 `true` 表示 TUN 设备（处理 IP 数据报），为 `false` 表示 TAP 设备（处理以太网帧）。
 *
 * 要创建 TUN 设备，调用此函数前应先以 root 身份执行：
 *
 *     ip tuntap add mode tun user `username` name `devname`
 */

TunTapFD::TunTapFD( const string& devname, const bool is_tun )
  : FileDescriptor( ::CheckSystemCall( "open", open( CLONEDEV, O_RDWR | O_CLOEXEC ) ) )
{
  struct ifreq tun_req
  {};

  tun_req.ifr_flags = static_cast<int16_t>( ( is_tun ? IFF_TUN : IFF_TAP ) | IFF_NO_PI ); // 不包含包信息头

  // 将 devname 复制到 ifr_name，并确保以空字符结尾

  strncpy( static_cast<char*>( tun_req.ifr_name ), devname.data(), IFNAMSIZ - 1 );
  tun_req.ifr_name[IFNAMSIZ - 1] = '\0';

  CheckSystemCall( "ioctl", ioctl( fd_num(), TUNSETIFF, static_cast<void*>( &tun_req ) ) );
}
