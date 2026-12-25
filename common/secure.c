#include "ch32fun.h"
#include <string.h>
#include "secure.h"

// In RAM, like compress(): from flash one tag takes 5 ms.
static uint32_t k[64] = {
	0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
	0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
	0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
	0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
	0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
	0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
	0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
	0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };

#define ROR( x, n ) ( ( x ) >> ( n ) | ( x ) << ( 32 - ( n ) ) )

// Eight variables, not an array: they stay in registers, which makes it several times faster.
__HIGH_CODE __attribute__((noinline)) static void compress( struct sha256 * s )
{
	uint32_t w[16], a = s->h[0], b = s->h[1], c = s->h[2], d = s->h[3], e = s->h[4], f = s->h[5], g = s->h[6], h = s->h[7];
	for( int i = 0; i < 16; i++ )
		w[i] = s->block[4 * i] << 24 | s->block[4 * i + 1] << 16 | s->block[4 * i + 2] << 8 | s->block[4 * i + 3];
	for( int i = 0; i < 64; i++ )
	{
		if( i >= 16 )
		{
			uint32_t x = w[( i + 1 ) & 15], y = w[( i + 14 ) & 15];
			w[i & 15] += ( ROR( x, 7 ) ^ ROR( x, 18 ) ^ x >> 3 ) + w[( i + 9 ) & 15] + ( ROR( y, 17 ) ^ ROR( y, 19 ) ^ y >> 10 );
		}
		uint32_t t1 = h + ( ROR( e, 6 ) ^ ROR( e, 11 ) ^ ROR( e, 25 ) ) + ( g ^ ( e & ( f ^ g ) ) ) + k[i] + w[i & 15];
		uint32_t t2 = ( ROR( a, 2 ) ^ ROR( a, 13 ) ^ ROR( a, 22 ) ) + ( ( a & b ) | ( c & ( a | b ) ) );
		h = g; g = f; f = e; e = d + t1;
		d = c; c = b; b = a; a = t1 + t2;
	}
	s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d;
	s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}

void sha256_init( struct sha256 * s )
{
	static const uint32_t h[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
	memcpy( s->h, h, sizeof(h) );
	s->len = 0;
}

__HIGH_CODE void sha256_add( struct sha256 * s, const void * data, int len )
{
	uint32_t at = s->len & 63;
	s->len += len;
	for( const uint8_t * p = data; len--; )
	{
		s->block[at++] = *p++;
		if( at < 64 ) continue;
		compress( s );
		at = 0;
	}
}

void sha256_end( struct sha256 * s, uint8_t out[32] )
{
	static const uint8_t pad[64] = { 0x80 };
	uint32_t bits = s->len * 8;
	uint8_t end[8] = { 0, 0, 0, 0, bits >> 24, bits >> 16, bits >> 8, bits };
	sha256_add( s, pad, 1 + ( ( 55 - s->len ) & 63 ) );
	sha256_add( s, end, 8 );
	for( int i = 0; i < 32; i++ ) out[i] = s->h[i / 4] >> ( 24 - 8 * ( i & 3 ) );
}

// HMAC-SHA256 over label, a, b
static void mac( const uint8_t * key, int key_len, char label, const void * a, int a_len, const void * b, int b_len, uint8_t out[32] )
{
	struct sha256 s;
	uint8_t pad[64];
	for( int i = 0; i < 64; i++ ) pad[i] = ( i < key_len ? key[i] : 0 ) ^ 0x36;
	sha256_init( &s );
	sha256_add( &s, pad, 64 );
	sha256_add( &s, &label, 1 );
	sha256_add( &s, a, a_len );
	sha256_add( &s, b, b_len );
	sha256_end( &s, out );
	for( int i = 0; i < 64; i++ ) pad[i] ^= 0x36 ^ 0x5c;
	sha256_init( &s );
	sha256_add( &s, pad, 64 );
	sha256_add( &s, out, 32 );
	sha256_end( &s, out );
}

static uint8_t pool[32];

void secure_seed( const void * data, int len ) { mac( pool, 32, 'E', data, len, 0, 0, pool ); }

void secure_nonce( uint8_t out[NONCE_LEN] )
{
	uint8_t full[32];
	uint32_t now = SysTick->CNTL;
	secure_seed( &now, sizeof(now) );
	mac( pool, 32, 'N', 0, 0, 0, 0, full );
	memcpy( out, full, NONCE_LEN );
}

// The key of the session goes into the same two blocks every time: keep the state after them.
static void mac_prepare( struct session * s, const uint8_t key[32] )
{
	uint8_t pad[64];
	struct sha256 h;
	for( int i = 0; i < 64; i++ ) pad[i] = ( i < 32 ? key[i] : 0 ) ^ 0x36;
	sha256_init( &h );
	sha256_add( &h, pad, 64 );
	memcpy( s->inner, h.h, sizeof(s->inner) );
	for( int i = 0; i < 64; i++ ) pad[i] ^= 0x36 ^ 0x5c;
	sha256_init( &h );
	sha256_add( &h, pad, 64 );
	memcpy( s->outer, h.h, sizeof(s->outer) );
}

void session_start( struct session * s, const uint8_t * key, const uint8_t * host, const uint8_t * programmer )
{
	uint8_t session_key[32];
	mac( key, KEY_LEN, 'S', host, NONCE_LEN, programmer, NONCE_LEN, session_key );
	mac_prepare( s, session_key );
	s->count = 0;
}

void session_pair( struct session * s, const uint8_t secret[32], const uint8_t client[32], const uint8_t programmer[32], uint8_t mask[KEY_LEN] )
{
	uint8_t full[32];
	mac( secret, 32, 'S', client, 32, programmer, 32, full );
	mac_prepare( s, full );
	s->count = 0;
	mac( secret, 32, 'K', client, 32, programmer, 32, full );
	memcpy( mask, full, KEY_LEN );
}

void session_proof( const uint8_t * key, const uint8_t * host, const uint8_t * programmer, uint8_t out[PROOF_LEN] )
{
	uint8_t full[32];
	mac( key, KEY_LEN, 'P', host, NONCE_LEN, programmer, NONCE_LEN, full );
	memcpy( out, full, PROOF_LEN );
}

void session_tag( const struct session * s, char direction, const uint8_t * data, int len, uint8_t out[TAG_LEN] )
{
	uint8_t full[32], head[5] = { direction, s->count, s->count >> 8, s->count >> 16, s->count >> 24 };
	struct sha256 h;
	memcpy( h.h, s->inner, sizeof(h.h) );
	h.len = 64;
	sha256_add( &h, head, sizeof(head) );
	sha256_add( &h, data, len );
	sha256_end( &h, full );
	memcpy( h.h, s->outer, sizeof(h.h) );
	h.len = 64;
	sha256_add( &h, full, 32 );
	sha256_end( &h, full );
	memcpy( out, full, TAG_LEN );
}

int secure_equal( const uint8_t * a, const uint8_t * b, int len )
{
	uint8_t diff = 0;
	while( len-- ) diff |= *a++ ^ *b++;
	return !diff;
}
