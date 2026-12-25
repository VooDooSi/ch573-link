// Pairing without a computer: hold the button (PB23) of the programmer and of the dongle for 2 s, or send minichlink -X pair
// to each. For 30 s, or until it worked once, the programmer hands its name and key over to one host over Bluetooth.
//
//   host:       PAIR, X25519 public key (32), random bytes (16) that the programmer mixes into its own
//   programmer: PAIR, X25519 public key (32); or only PAIR when it is not open for pairing
//   host:       tag, PAIR             it has the secret; the tags are those of secure.h
//   programmer: tag, name (16, filled up with 0), key (16) XOR mask
//
// This keeps out who only listens. Who sends in these 30 s, before the right one, gets the key: then the other side stays
// without it, which shows.
#pragma once
#include <stdint.h>
#include "secure.h"

#define PAIR_HELLO_LEN     ( 1 + 32 + 16 )
// In the advertisement of an open programmer, as manufacturer specific data
#define PAIR_MARK          0xff, 0xff, PAIR

// The BOOT button (PB22), held for 5 s until the LED stays on and then released, changes the role. After a start the LED blinks
// once for a programmer and twice for a dongle.

uint32_t millis( void ); // call it at least once a minute

void pair_init( void ); // shows the role, 0.3 or 0.6 s
int pair_poll( int * restart ); // the buttons and the time; returns 1 while pairing is open
void pair_led( int normal ); // blinks while open, on when the BOOT button may be released; normal: 1 on, 0 off, -1 somebody else sets the LED
void pair_done( void ); // it worked: closed, and the LED on for 2 s
int pair_command( const char * command, int len, char * reply ); // minichlink -X pair. Length of the reply, or -1

const uint8_t * pair_public( void ); // of this side
// The session and the mask from the public key of the other side; 0 = a bad one. Takes a while.
int pair_derive( const uint8_t other[32], int host, struct session * s, uint8_t mask[KEY_LEN] );
