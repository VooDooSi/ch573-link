#pragma once
#include <stdint.h>
#include "secure.h"

#define FRAME_MAX          ( 2 + 8 + 264 ) // length, tag (secure.h), what a HID report holds
// 5179xxxx-6e25-4c0e-9d5f-573c5b7a0573: 0001 service, 0002 command, 0003 reply
#define UUID( n )          { 0x73, 0x05, 0x7a, 0x5b, 0x3c, 0x57, 0x5f, 0x9d, 0x0e, 0x4c, 0x25, 0x6e, n, 0x00, 0x79, 0x51 }

// Only one role runs, so both use the same memory: there is little left for the stack.
extern uint8_t rx[FRAME_MAX + 2], tx[FRAME_MAX];
extern struct session session;

// connections: how many as peripheral, plus 4 times how many as central. Returns 0 if Bluetooth does not start.
int ble_lib_init( int connections );
