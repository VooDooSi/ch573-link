// The funprog protocol over Bluetooth LE. See docs/reference.md, "Bluetooth protocol".
#pragma once
#include <stdint.h>

void ble_init( void );
void ble_poll( void );
void ble_pair( int open ); // see pair.h; call it with every change

// A complete command from the host, or 0. The buffer stays valid until ble_reply().
uint8_t * ble_request( int * len );
void ble_reply( const uint8_t * data, int len );
