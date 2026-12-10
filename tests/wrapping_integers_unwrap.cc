#include "test_should_be.hh"
#include "wrapping_integers.hh"

#include <cstdint>
#include <exception>
#include <iostream>

using namespace std;

int main()
{
  try {
    // 解包 ISN 之后的第一个字节
    test_should_be( Wrap32( 1 ).unwrap( Wrap32( 0 ), 0 ), 1UL );
    // 解包第一次回绕后的第一个字节
    test_should_be( Wrap32( 1 ).unwrap( Wrap32( 0 ), UINT32_MAX ), ( 1UL << 32 ) + 1 );
    // 解包第三次回绕前的最后一个字节
    test_should_be( Wrap32( UINT32_MAX - 1 ).unwrap( Wrap32( 0 ), 3 * ( 1UL << 32 ) ), 3 * ( 1UL << 32 ) - 2 );
    // 解包第三次回绕前的倒数第 10 个字节
    test_should_be( Wrap32( UINT32_MAX - 10 ).unwrap( Wrap32( 0 ), 3 * ( 1UL << 32 ) ), 3 * ( 1UL << 32 ) - 11 );
    // 非零 ISN
    test_should_be( Wrap32( UINT32_MAX ).unwrap( Wrap32( 10 ), 3 * ( 1UL << 32 ) ), 3 * ( 1UL << 32 ) - 11 );
    // 大偏移量解包
    test_should_be( Wrap32( UINT32_MAX ).unwrap( Wrap32( 0 ), 0 ), static_cast<uint64_t>( UINT32_MAX ) );
    // 解包非零 ISN 本身
    test_should_be( Wrap32( 16 ).unwrap( Wrap32( 16 ), 0 ), 0UL );

    // 非零 ISN 下的大偏移量解包
    test_should_be( Wrap32( 15 ).unwrap( Wrap32( 16 ), 0 ), static_cast<uint64_t>( UINT32_MAX ) );
    // 非零 ISN 下的大偏移量解包
    test_should_be( Wrap32( 0 ).unwrap( Wrap32( INT32_MAX ), 0 ), static_cast<uint64_t>( INT32_MAX ) + 2 );
    // 非零 ISN 下的临界大偏移量解包
    test_should_be( Wrap32( UINT32_MAX ).unwrap( Wrap32( INT32_MAX ), 0 ), static_cast<uint64_t>( 1 ) << 31 );
    // 非零 ISN 下接近临界的大偏移量解包
    test_should_be( Wrap32( UINT32_MAX ).unwrap( Wrap32( 1UL << 31 ), 0 ),
                    static_cast<uint64_t>( UINT32_MAX ) >> 1 );
    // 非零 ISN 且较小非零 checkpoint 下的大偏移量解包
    // 测试贡献者：Thanawan Atchariyachanvanit
    test_should_be( Wrap32( 0 ).unwrap( Wrap32( 1 ), 1 ), static_cast<uint64_t>( UINT32_MAX ) );
  } catch ( const exception& e ) {
    cerr << e.what() << "\n";
    return 1;
  }

  return EXIT_SUCCESS;
}
