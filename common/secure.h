// Shared key for the Bluetooth link. See docs/reference.md, "Bluetooth protocol".
#pragma once
#include <stdint.h>

#define KEY_LEN            16
#define NONCE_LEN          16
#define PROOF_LEN          16 // of the programmer, in its hello
#define TAG_LEN            8  // in front of every command and reply
#define PAIR               0xfd // see pair.h
#define HELLO              0xff // firmware without keys stops reading a command there: the nonce never reaches its target

struct sha256 { uint32_t h[8], len; uint8_t block[64]; };
void sha256_init( struct sha256 * s );
void sha256_add( struct sha256 * s, const void * data, int len );
void sha256_end( struct sha256 * s, uint8_t out[32] );

void secure_seed( const void * data, int len );
void secure_nonce( uint8_t out[NONCE_LEN] ); // never the same twice

struct session { uint32_t inner[8], outer[8], count; };
void session_start( struct session * s, const uint8_t * key, const uint8_t * host, const uint8_t * programmer );
// From the secret of an X25519 exchange: a session, and what hides the key that the programmer hands over in it.
void session_pair( struct session * s, const uint8_t secret[32], const uint8_t client[32], const uint8_t programmer[32], uint8_t mask[KEY_LEN] );
void session_proof( const uint8_t * key, const uint8_t * host, const uint8_t * programmer, uint8_t out[PROOF_LEN] );
void session_tag( const struct session * s, char direction, const uint8_t * data, int len, uint8_t out[TAG_LEN] ); // 'C' or 'R'
int secure_equal( const uint8_t * a, const uint8_t * b, int len );
