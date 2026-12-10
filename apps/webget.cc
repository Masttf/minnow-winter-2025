#include "tcp_minnow_socket.hh"

#include <cstdlib>
#include <iostream>
#include <span>
#include <string>

using namespace std;

void get_URL( const string& host, const string& path )
{
  Address addr = Address( host, "http" );
  CS144TCPSocket tcp;
  tcp.connect( addr );

  // 构建完整的 HTTP 请求
  string request = "GET " + path + " HTTP/1.1\r\n";
  request += "Host: " + host + "\r\n";
  request += "Connection: close\r\n";
  request += "\r\n"; // 空行表示请求头结束

  // 发送请求
  tcp.write( request );

  // 服务器响应后会把eof置为true，这样客户端就知道响应了
  // 读取响应直到 EOF
  while ( !tcp.eof() ) {
    string buffer;
    tcp.read( buffer );
    cout << buffer;
  }
  tcp.wait_until_closed();
}

int main( int argc, char* argv[] )
{
  try {
    if ( argc <= 0 ) {
      abort(); // 严谨起见：当 argc <= 0 时不尝试访问 argv[0]。
    }

    auto args = span( argv, argc );

    // 本程序接受两个命令行参数：主机名以及 URL 的 "path" 部分。
    // 除非同时提供了这两个参数（加上程序名本身，参数总数 argc = 3），
    // 否则打印用法说明。
    if ( argc != 3 ) {
      cerr << "Usage: " << args.front() << " HOST PATH\n";
      cerr << "\tExample: " << args.front() << " stanford.edu /class/cs144\n";
      return EXIT_FAILURE;
    }

    // 获取命令行参数。
    const string host { args[1] };
    const string path { args[2] };

    // 调用学生编写的函数。
    get_URL( host, path );
  } catch ( const exception& e ) {
    cerr << e.what() << "\n";
    return EXIT_FAILURE;
  }

  return EXIT_SUCCESS;
}
