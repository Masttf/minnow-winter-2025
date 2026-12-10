#pragma once

#include "file_descriptor.hh"

#include <string>

/** @brief 指向 [Linux TUN/TAP](https://www.kernel.org/doc/Documentation/networking/tuntap.txt) 设备的 FileDescriptor。 */
class TunTapFD : public FileDescriptor
{
public:
  /** @brief 打开一个已存在的持久化 [TUN 或 TAP 设备](https://www.kernel.org/doc/Documentation/networking/tuntap.txt)。 */
  explicit TunTapFD( const std::string& devname, bool is_tun );
};

/** @brief 指向 [Linux TUN](https://www.kernel.org/doc/Documentation/networking/tuntap.txt) 设备的 FileDescriptor。 */
class TunFD : public TunTapFD
{
public:
  /** @brief 打开一个已存在的持久化 [TUN 设备](https://www.kernel.org/doc/Documentation/networking/tuntap.txt)。 */
  explicit TunFD( const std::string& devname ) : TunTapFD( devname, true ) {}
};

/** @brief 指向 [Linux TAP](https://www.kernel.org/doc/Documentation/networking/tuntap.txt) 设备的 FileDescriptor。 */
class TapFD : public TunTapFD
{
public:
  /** @brief 打开一个已存在的持久化 [TAP 设备](https://www.kernel.org/doc/Documentation/networking/tuntap.txt)。 */
  explicit TapFD( const std::string& devname ) : TunTapFD( devname, false ) {}
};
