// X25519 (RFC 7748). Small and without branches or addresses that depend on the secret. Numbers are kept modulo
// 2^256 - 38, twice the prime 2^255 - 19, and reduced to the prime only at the end.
#include <string.h>
#include "x25519.h"

typedef uint32_t num[8];

const uint8_t x25519_base[32] = { 9 };

// r += c * 2^256, which is c * 38. The second round takes the carry of the first.
static void fold( num r, uint32_t c )
{
	for( int round = 0; round < 2; round++ )
	{
		uint64_t x = (uint64_t)c * 38;
		for( int i = 0; i < 8; i++, x >>= 32 ) r[i] = x += r[i];
		c = x;
	}
}

static void add( num r, const num a, const num b )
{
	uint64_t x = 0;
	for( int i = 0; i < 8; i++, x >>= 32 ) r[i] = x += (uint64_t)a[i] + b[i];
	fold( r, x );
}

static void sub( num r, const num a, const num b )
{
	int64_t x = 0;
	for( int i = 0; i < 8; i++, x >>= 32 ) r[i] = x += (int64_t)a[i] - b[i];
	for( int round = 0; round < 2; round++ )
	{
		x *= 38; // 0 or -1 was borrowed from 2^256
		for( int i = 0; i < 8; i++, x >>= 32 ) r[i] = x += r[i];
	}
}

static void mul( num r, const num a, const num b )
{
	uint32_t t[16] = { 0 };
	for( int i = 0; i < 8; i++ )
	{
		uint64_t x = 0;
		for( int j = 0; j < 8; j++, x >>= 32 ) t[i + j] = x += (uint64_t)a[i] * b[j] + t[i + j];
		t[i + 8] = x;
	}
	uint64_t x = 0;
	for( int i = 0; i < 8; i++, x >>= 32 ) r[i] = x += (uint64_t)t[i + 8] * 38 + t[i];
	fold( r, x );
}

static void swap( num a, num b, uint32_t yes )
{
	for( int i = 0; i < 8; i++ )
	{
		uint32_t d = ( a[i] ^ b[i] ) & -yes;
		a[i] ^= d;
		b[i] ^= d;
	}
}

void x25519( uint8_t out[32], const uint8_t secret[32], const uint8_t point[32] )
{
	static const num a24 = { 121665 };
	uint8_t k[32];
	num x1, x2 = { 1 }, z2 = { 0 }, x3, z3 = { 1 }, a, b;
	uint32_t swapped = 0;
	memcpy( k, secret, 32 );
	k[0] &= 248;
	k[31] = ( k[31] & 127 ) | 64;
	memcpy( x1, point, 32 );
	x1[7] &= 0x7fffffff;
	memcpy( x3, x1, sizeof(num) );
	for( int i = 254; i >= 0; i-- )
	{
		uint32_t bit = k[i / 8] >> ( i & 7 ) & 1;
		swap( x2, x3, swapped ^ bit );
		swap( z2, z3, swapped ^ bit );
		swapped = bit;
		add( a, x2, z2 );
		sub( b, x2, z2 );
		add( x2, x3, z3 );
		sub( z2, x3, z3 );
		mul( z3, z2, a ); // DA
		mul( x3, x2, b ); // CB
		mul( a, a, a ); // AA
		mul( b, b, b ); // BB
		add( x2, z3, x3 );
		sub( z3, z3, x3 );
		mul( x3, x2, x2 );
		mul( z3, z3, z3 );
		mul( z3, z3, x1 );
		mul( x2, a, b );
		sub( b, a, b ); // E
		mul( z2, b, a24 );
		add( z2, z2, a );
		mul( z2, z2, b );
	}
	swap( x2, x3, swapped );
	swap( z2, z3, swapped );

	// x2 / z2: z2 to the power of the prime - 2, which has zeros only in bits 2 and 4
	memcpy( a, z2, sizeof(num) );
	for( int i = 253; i >= 0; i-- )
	{
		mul( a, a, a );
		if( i != 2 && i != 4 ) mul( a, a, z2 );
	}
	mul( a, x2, a );

	// The number is below 2^256: take off the prime up to twice, each time only when it fits.
	for( int round = 0; round < 2; round++ )
	{
		uint64_t x = 19;
		for( int i = 0; i < 8; i++, x >>= 32 ) b[i] = x += a[i];
		uint32_t fits = ( b[7] >> 31 | (uint32_t)x ) & 1; // a + 19 >= 2^255
		b[7] -= 0x80000000;
		swap( a, b, fits );
	}
	memcpy( out, a, 32 );
	memset( k, 0, sizeof(k) );
}
