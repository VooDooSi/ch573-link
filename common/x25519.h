// X25519 (RFC 7748): two sides make a common secret in the open.
#pragma once
#include <stdint.h>

extern const uint8_t x25519_base[32];
void x25519( uint8_t out[32], const uint8_t secret[32], const uint8_t point[32] ); // all zero: the point was a bad one
