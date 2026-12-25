#include "ch32fun.h"
#include <string.h>
#include "pair.h"
#include "x25519.h"
#include "settings.h"

#define PIN_LED            PA8  // active low
#define PIN_BUTTON         PB23 // to GND. The chip must be set to use its reset pin as GPIO: minichlink -C isp -D
#define PIN_BOOT           PB22 // to GND
#define HOLD_MS            2000
#define ROLE_HOLD_MS       5000
#define OPEN_MS            30000
#define DONE_MS            2000

static int open, done, role_next;
static uint32_t since; // opened or done
static uint8_t own_secret[32], own_public[32];

// The SysTick of the CH573 counts down. It wraps after 71 s.
uint32_t millis( void )
{
	static uint32_t last, ms;
	uint32_t passed = ( last - funSysTick32() ) / DELAY_MS_TIME;
	last -= passed * DELAY_MS_TIME;
	return ms += passed;
}

static void open_now( void )
{
	secure_nonce( own_secret );
	secure_nonce( own_secret + 16 );
	x25519( own_public, own_secret, x25519_base );
	open = 1;
	done = 0;
	since = millis();
}

static void close_now( void )
{
	open = 0;
	memset( own_secret, 0, sizeof(own_secret) );
}

static int has_button( void ) { return !( R8_GLOB_CFG_INFO & RB_CFG_RESET_EN ); }

void pair_init( void )
{
	if( has_button() ) funPinMode( PIN_BUTTON, GPIO_CFGLR_IN_PU );
	funPinMode( PIN_BOOT, GPIO_CFGLR_IN_PU );
	for( int i = 0; i <= settings_dongle; i++ )
	{
		funDigitalWrite( PIN_LED, FUN_LOW );
		Delay_Ms( 150 );
		funDigitalWrite( PIN_LED, FUN_HIGH );
		Delay_Ms( 150 );
	}
}

// The role changes when the button is released: still pressed at the reset, it would start the bootloader.
static void poll_boot( uint32_t now, int * restart )
{
	static uint32_t since_up;
	static int was_up; // a button that is pressed from the start on does not count
	if( funDigitalRead( PIN_BOOT ) )
	{
		if( role_next && settings_set_role( !settings_dongle ) ) *restart = 1;
		role_next = 0;
		was_up = 1;
		since_up = now;
	}
	else if( was_up && now - since_up >= ROLE_HOLD_MS ) role_next = 1;
}

int pair_poll( int * restart )
{
	static uint32_t pressed_at;
	static int pressed, used;
	uint32_t now = millis();
	poll_boot( now, restart );
	int down = has_button() && !funDigitalRead( PIN_BUTTON );
	if( down != pressed )
	{
		uint32_t when = funSysTick32(); // a finger is random
		secure_seed( &when, sizeof(when) );
		pressed = down;
		pressed_at = now;
		used = 0;
	}
	if( pressed && !used && now - pressed_at >= HOLD_MS )
	{
		used = 1;
		open_now();
	}
	else if( open && now - since >= OPEN_MS ) close_now();
	return open;
}

void pair_led( int normal )
{
	static int shown;
	uint32_t now = millis();
	if( done && now - since >= DONE_MS ) done = 0;
	int on = role_next || done ? 1 : open ? now / 125 & 1 : normal;
	if( on < 0 && !shown ) return;
	shown = role_next || open || done;
	funDigitalWrite( PIN_LED, on > 0 ? FUN_LOW : FUN_HIGH );
}

void pair_done( void )
{
	close_now();
	done = 1;
	since = millis();
}

int pair_command( const char * command, int len, char * reply )
{
	if( len != 4 || memcmp( command, "pair", 4 ) ) return -1;
	open_now();
	memcpy( reply, "OK", 2 );
	return 2;
}

const uint8_t * pair_public( void ) { return own_public; }

int pair_derive( const uint8_t other[32], int host, struct session * s, uint8_t mask[KEY_LEN] )
{
	uint8_t secret[32], any = 0;
	x25519( secret, own_secret, other );
	for( int i = 0; i < 32; i++ ) any |= secret[i];
	session_pair( s, secret, host ? own_public : other, host ? other : own_public, mask );
	memset( secret, 0, sizeof(secret) );
	return any != 0;
}
