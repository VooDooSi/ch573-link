// minichlink's requests over USB HID, and the way to the USB bootloader.
#pragma once
#include <stdint.h>

#define USB_REPLY_MAX 255 // the reply report starts with its length in one byte

void usb_start( void ); // after settings_load()

// A request from the host, or 0. The buffer stays valid until usb_reply().
uint8_t * usb_request( int * len );
uint8_t * usb_reply_buffer( void ); // USB_REPLY_MAX bytes
void usb_reply( int len );

void boot_start( void ); // right after SystemInit()
void boot_command( const char * buffer, unsigned len ); // minichlink -X boot, -X boot-erase
void boot_poll( void );

void usb_restart( void ); // reset, seen as a detach by the host
