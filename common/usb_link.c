// USB side of the programmer and of the dongle: minichlink's requests as HID feature reports, and the way to the bootloader.
// Follows https://github.com/cnlohr/ch570funprog (MIT, Copyright (c) 2026 cnlohr).

#include "ch32fun.h"
#include <string.h>
#include "fsusb.h"
#include "isp_jump.h"
#include "usb_link.h"
#include "flash.h"

// The largest HID report is 264 bytes with its id.
__attribute__((aligned(4))) static uint8_t request[268];
__attribute__((aligned(4))) static uint8_t reply[268];
static volatile int request_len; // a request is being received or waits for the main loop
static volatile int requests_done;
static volatile int reply_ready;
static volatile int reply_wanted; // the host asked before the reply was ready: length it wants

struct usb_serial usb_serial = { .type = 3 };

void usb_start( void )
{
	char text[12] = "573D-";
	const int head = settings_dongle ? 5 : 4;
	text[head - 1] = '-';
	factory_id( text + head );
	for( int i = 0; i < head + 6; i++ ) usb_serial.text[i] = text[i];
	usb_serial.len = 2 + 2 * ( head + 6 );
	USBFSSetup();
}

int HandleHidUserSetReportSetup( struct _USBState * ctx, tusb_control_request_t * req )
{
	int id = req->wValue & 0xff;
	if( id < 0xaa || id > 0xae || req->wLength > sizeof(request) ) return -1;
	if( request_len && !ctx->pCtrlPayloadPtr )
	{
		// The main loop still works on the last one. If it never finishes, new firmware is the only way out.
		static int refused;
		static int refused_request;
		if( refused_request != requests_done ) refused = 0;
		refused_request = requests_done;
		if( ++refused >= 8 && isp_known() ) isp_request();
		return -1;
	}
	reply_ready = 0;
	reply_wanted = 0;
	ctx->pCtrlPayloadPtr = request;
	request_len = req->wLength;
	return req->wLength;
}

int HandleHidUserGetReportSetup( struct _USBState * ctx, tusb_control_request_t * req )
{
	int id = req->wValue & 0xff;
	if( id < 0xaa || id > 0xae ) return -1;
	int len = req->wLength < sizeof(reply) ? req->wLength : sizeof(reply);
	if( !reply_ready )
	{
		reply_wanted = len; // NAK; the main loop answers
		return 0;
	}
	reply_ready = 0;
	ctx->pCtrlPayloadPtr = reply;
	return len;
}

void HandleHidUserReportDataOut( struct _USBState * ctx, uint8_t * data, int len ) { }

int HandleHidUserReportDataIn( struct _USBState * ctx, uint8_t * data, int len )
{
	memset( data, 0, len );
	return len;
}

void HandleHidUserReportOutComplete( struct _USBState * ctx ) { }

// First packet of a reply the host is already waiting for; the USB interrupt sends the rest.
static void send_wanted_reply( void )
{
	struct _USBState * ctx = &USBFSCTX;
	int len = reply_wanted < DEF_USBD_UEP0_SIZE ? reply_wanted : DEF_USBD_UEP0_SIZE;
	memcpy( CTRL0BUFF, reply, len );
	ctx->pCtrlPayloadPtr = reply + len;
	ctx->USBFS_SetupReqLen = reply_wanted - len;
	UEP_CTRL_LEN(0) = len;
	UEP_CTRL_TX(0) = CHECK_USBFS_UEP_T_AUTO_TOG | USBFS_UEP_T_RES_ACK | USBFS_UEP_T_TOG;
	reply_wanted = 0;
}

uint8_t * usb_request( int * len )
{
	if( !request_len || USBFSCTX.pCtrlPayloadPtr ) return 0;
	*len = request_len - 1;
	return request + 1; // byte 0 is the report id
}

uint8_t * usb_reply_buffer( void ) { return reply + 1; }

void usb_reply( int len )
{
	reply[0] = len;
	__disable_irq();
	if( reply_wanted ) send_wanted_reply();
	else reply_ready = 1;
	request_len = 0;
	requests_done++;
	__enable_irq();
}

////////////////////////////////////////////////////////////////
// Bootloader
////////////////////////////////////////////////////////////////

enum { BOOT_NO, BOOT_JUMP, BOOT_ERASE };
static int boot_request;

static int is_command( const char * buffer, unsigned len, const char * name )
{
	return len == strlen( name ) && memcmp( buffer, name, len ) == 0;
}

void boot_command( const char * buffer, unsigned len )
{
	if( is_command( buffer, len, "boot" ) )
	{
		if( isp_known() ) boot_request = BOOT_JUMP;
	}
	else if( is_command( buffer, len, "boot-erase" ) )
	{
		boot_request = BOOT_ERASE;
	}
}

void usb_restart( void )
{
	USBFSReset();
	Delay_Ms( 20 );
	SYS_SAFE_ACCESS( R8_RST_WDOG_CTRL |= RB_SOFTWARE_RESET; );
	while( 1 );
}

void boot_start( void )
{
	if( isp_requested() ) isp_jump();
}

void boot_poll( void )
{
	if( !boot_request ) return;
	Delay_Ms( 200 ); // minichlink still collects the reply
	if( boot_request == BOOT_JUMP ) isp_request();
	isp_erase_and_reset();
}
