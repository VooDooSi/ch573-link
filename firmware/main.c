// CH573 programmer for WCH chips: minichlink over USB HID or Bluetooth LE (funprog protocol), SWIO and RVSWD.
// With the role of the dongle everything after the start is in dongle.c.

#include "ch32fun.h"
#include <string.h>
#include "fsusb.h"
#include "usb_link.h"
#include "ble.h"
#include "settings.h"
#include "ota.h"
#include "dongle.h"
#include "pair.h"

#include "funprog_config.h"
#include "funprog_port.h"
#include "../ch32fun/minichlink/funprog/funprog_rvswdio.h"
#include "bitbang_rvswdio_ch573.h"
#include "../ch32fun/minichlink/funprog/funprog_ch5xx.h"
#include "write_block.h"
#define WriteBlock write_block
#define ReadBinaryBlob read_blob
#include "../ch32fun/minichlink/funprog/funprog_logic.h"
#undef WriteBlock
#undef ReadBinaryBlob

// minichlink -X NAME comes to handle() first
static void VendorCommand( const char * buffer, unsigned short len ) { }

// Key, name and bootloader only over USB: whoever holds the programmer may change them.
static int handle( uint8_t * command, int len, uint8_t * answer, int max, int from_usb, int * restart )
{
	uint8_t status;
	if( ota_command( command, len, &status, restart ) )
	{
		answer[0] = status;
		return 1;
	}
	if( len >= 4 && command[0] == 0xfe && command[1] == 0xee )
	{
		const char * text = (const char *)command + 4;
		int text_len = command[2] | command[3] << 8;
		if( !from_usb || text_len > len - 4 ) return 0;
		int n = settings_command( text, text_len, (char *)answer, "", restart, restart );
		if( n < 0 ) n = pair_command( text, text_len, (char *)answer );
		if( n >= 0 ) return n;
		boot_command( text, text_len );
		return 0;
	}
	// After -E minichlink writes with 0x12: length, erase, address. HandleCommandBuffer() wants the address first and would write
	// nothing. 0x0b does the same and erases once more.
	if( len >= 72 && command[0] == 0xfe && command[1] == 0x12 && command[2] == 64 && command[7] > 1 )
	{
		command[1] = 0x0b;
		memmove( command + 2, command + 4, 68 );
		command[70] = command[71] = 0xff;
	}
	if( len < 2 || command[0] != 0xfe || command[1] != 0x0b ) write_end( &state );
	return HandleCommandBuffer( command, len, answer, max );
}

int main()
{
	SystemInit();
	boot_start();
	funGpioInitAll();

	STATUS_LED_OFF;
	funPinMode( PIN_LED, GPIO_CFGLR_OUT_10Mhz_PP );
	settings_load();
	pair_init();
	if( settings_dongle ) dongle_main();

	// The target pins stay inputs until minichlink opens the target.
	funPinMode( PIN_SWD, GPIO_CFGLR_IN_PUPD );
	funPinMode( PIN_SWC, GPIO_CFGLR_IN_PUPD );

	usb_start();
	ble_init();

	int restart = 0;
	while( 1 )
	{
		ble_poll();
		ble_pair( pair_poll( &restart ) );
		pair_led( -1 );
		int len;
		uint8_t * command = ble_request( &len );
		if( command )
		{
			__attribute__((aligned(4))) static uint8_t answer[264];
			ble_reply( answer, handle( command, len, answer, sizeof(answer), 0, &restart ) );
		}

		command = usb_request( &len );
		if( command ) usb_reply( handle( command, len, usb_reply_buffer(), USB_REPLY_MAX, 1, &restart ) );
		write_poll( &state );
		boot_poll();
		if( restart )
		{
			for( int i = 0; i < 5000; i++ ) // the reply is still on its way
			{
				ble_poll();
				Delay_Us( 100 );
			}
			usb_restart();
		}
	}
}
