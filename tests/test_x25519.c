// The vectors of RFC 7748, 5.2, and two results of another library (OpenSSL).
//   gcc -O2 -Wall -Icommon tests/test_x25519.c common/x25519.c -o test_x25519 && ./test_x25519
#include <stdio.h>
#include <string.h>
#include "x25519.h"

static int failed;
static void hex( uint8_t out[32], const char * s ) { for( int i = 0; i < 32; i++ ) { unsigned v; sscanf( s + 2 * i, "%2x", &v ); out[i] = v; } }
static void check( const char * what, const uint8_t got[32], const char * want )
{
	uint8_t w[32];
	hex( w, want );
	if( memcmp( got, w, 32 ) ) { failed++; printf( "%s\n", what ); }
}
static void one( const char * k, const char * u, const char * want )
{
	uint8_t a[32], b[32], r[32];
	hex( a, k ); hex( b, u );
	x25519( r, a, b );
	check( k, r, want );
}

int main()
{
	one( "a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4", "e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c",
		"c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552" );
	one( "4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d", "e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493",
		"95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957" );
	one( "77076d0a7318a57d3c16c17251b26645df4c2f92ebc0992ac177fba51db92c2a", "0900000000000000000000000000000000000000000000000000000000000000",
		"f8a9535a2d2ff605e8e144d54f4ef5c62313a2055dbb21fddd3fd9c299eb015d" );
	one( "77076d0a7318a57d3c16c17251b26645df4c2f92ebc0992ac177fba51db92c2a", "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f",
		"ec555394277877e3ef665c2af39d396d8572f112cc8ce2af0972cb6a3989406d" );

	// Iterated: the result becomes the secret, the secret the point.
	uint8_t k[32] = { 9 }, u[32] = { 9 }, r[32];
	for( int i = 1; i <= 1000; i++ )
	{
		x25519( r, k, u );
		memcpy( u, k, 32 );
		memcpy( k, r, 32 );
		if( i == 1 ) check( "1 round", k, "422c8e7a6227d7bca1350b3e2bb7279f7897b87bb6854b783c60e80311ae3079" );
	}
	check( "1000 rounds", k, "684cf59ba83309552800ef566f2f4d3c1c3887c49360e3875f2eb94d99532c51" );

	// Points that give zero with every secret must be seen as such: 0, 1 and the prime.
	static const char * bad[] = { "0000000000000000000000000000000000000000000000000000000000000000",
		"0100000000000000000000000000000000000000000000000000000000000000", "edffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f" };
	for( int i = 0; i < 3; i++ ) one( "4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d", bad[i], bad[0] );
	printf( "%d failed\n", failed );
	return failed != 0;
}
