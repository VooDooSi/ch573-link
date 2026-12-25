// USB dongle for the CH573 programmer: minichlink sees a programmer on USB, the commands go on over Bluetooth LE.

#include "ch32fun.h"
#include <string.h>
#include "dongle.h"
#include "usb_link.h"
#include "ble_central.h"
#include "settings.h"
#include "pair.h"
#include "ota.h"
#include "funprog_config.h"
#include "../ch32fun/minichlink/funprog/funprog_version.h"
#include "fsusb.h"

#define REPLY_TIMEOUT_MS   4000  // Windows gives up after 5 s
#define IDLE_CLOSE_MS      60000 // then the programmer is free for others

static void restart_after_reply( void )
{
	Delay_Ms( 500 ); // the reply is still on its way
	usb_restart();
}

void dongle_main( void )
{
	usb_start();
	link_init();

	uint32_t last_used = 0, started = 0;
	int waiting = 0, sent = 0, absent = 0, restart = 0;
	while( 1 )
	{
		uint32_t now = millis();
		link_poll();
		boot_poll();
		link_pair( pair_poll( &restart ) );
		pair_led( link_ready() );
		if( restart ) usb_restart();

		int len;
		uint8_t * command = usb_request( &len );
		uint8_t * reply = usb_reply_buffer();
		if( !command )
		{
			if( now - last_used > IDLE_CLOSE_MS )
			{
				last_used = now;
				link_close();
			}
			continue;
		}
		last_used = now;

		// Answered here, so that the dongle also works (and goes to the bootloader) without a programmer in range.
		if( command[0] == 0xfe && command[1] == 0xfd ) // version; minichlink starts with it
		{
			const int capabilities = ( PROGRAMMER_TYPE << 12 ) | CAPABILITIES;
			reply[0] = PROGRAMMER_VERSION_MAJOR;
			reply[1] = command[2];
			reply[2] = PROGRAMMER_VERSION_MINOR;
			reply[3] = capabilities >> 8;
			reply[4] = capabilities & 0xff;
			usb_reply( 5 );
			absent = 0;
			link_open();
			continue;
		}
		if( command[0] == 0xfe && command[1] == 0xee ) // minichlink -X
		{
			const char * name = (const char *)command + 4;
			int name_len = command[2] | command[3] << 8, changed = 0, n = 0;
			if( name_len <= len - 4 )
			{
				n = settings_command( name, name_len, (char *)reply, link_state(), &changed, &restart );
				if( n < 0 ) n = pair_command( name, name_len, (char *)reply );
				if( n < 0 ) boot_command( name, name_len );
				if( changed ) link_close();
				link_open();
			}
			usb_reply( n < 0 ? 0 : n );
			absent = 0;
			if( restart ) restart_after_reply();
			continue;
		}
		if( ota_command( command, len, reply, &restart ) )
		{
			usb_reply( 1 );
			if( restart ) restart_after_reply();
			continue;
		}

		if( !waiting )
		{
			waiting = 1;
			sent = 0;
			started = now;
			link_open();
		}
		if( !sent && link_ready() )
		{
			while( len > 1 && command[len - 1] == 0xff ) len--; // the programmer pads it again
			link_send( command, len );
			sent = 1;
			absent = 0;
		}
		int reply_len;
		uint8_t * answer = sent ? link_reply( &reply_len ) : 0;
		if( answer && reply_len <= USB_REPLY_MAX )
		{
			memcpy( reply, answer, reply_len );
			usb_reply( reply_len );
			waiting = 0;
		}
		else if( answer || ( sent && !link_ready() ) || absent || ( !sent && link_failed() ) || now - started > REPLY_TIMEOUT_MS )
		{
			if( sent ) link_close(); // a late reply must not answer the next command
			absent = !sent; // fail at once until minichlink starts again or the programmer appears
			usb_reply( 0 );
			waiting = 0;
		}
	}
}
