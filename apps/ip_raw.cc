#include "socket.hh"

using namespace std;

class RawSocket : public DatagramSocket
{
public:
  RawSocket() : DatagramSocket( AF_INET, SOCK_RAW, IPPROTO_RAW ) {}
};

int main()
{
  // 在此处构造一个 Internet 数据报或用户数据报，并按照 1 月 10 日课程演示的方式通过 RawSocket 发送
  RawSocket sock;
  string datagram;
  datagram += "Hello from CS144!!";
  sock.sendto( Address { " 1 " }, datagram );
  return 0;
}
