#include "ch32fun.h"
#include <string.h>
#include "flash.h"
#include "secure.h"
#include "ota.h"

// Firmware 1.0 was separate for each role and accepts only an image with its own text. This one is for both, so it has both
// texts, and it refuses an image that knows one role only.
static const char kind_programmer[] = "ch573-link firmware: programmer";
static const char kind_dongle[] = "ch573-link firmware: dongle";

enum { GOOD, BAD_SIZE, BAD_ORDER, BAD_FLASH, BAD_HASH, WRONG_KIND };

static uint32_t length, position;
static uint8_t hash[32];
static struct sha256 staged; // of what is in the flash; on the way, all at once would stop Bluetooth for 2 s

static uint32_t get32( const uint8_t * p ) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static int begin( const uint8_t * p, int len )
{
	length = position = 0;
	if( len < 36 || !get32( p ) || get32( p ) > FLASH_APP_MAX || ( get32( p ) & 3 ) ) return BAD_SIZE;
	length = get32( p );
	memcpy( hash, p + 4, 32 );
	sha256_init( &staged );
	return GOOD;
}

static int data( const uint8_t * p, int len )
{
	__attribute__((aligned(4))) uint8_t part[252];
	uint32_t offset = get32( p );
	int count = p[4];
	if( len < 5 + count || !count || count > sizeof(part) || ( count & 3 ) || offset + count > length ) return BAD_SIZE;
	if( offset != position ) return BAD_ORDER;
	memcpy( part, p + 5, count );
	// Sector by sector on the way: erasing everything at once would take longer than a command may.
	for( int i = 0; i < count; i += 4 )
		if( ( offset + i ) % FLASH_SECTOR == 0 && flash_erase_sector( FLASH_STAGING + offset + i ) ) return BAD_FLASH;
	if( flash_write( FLASH_STAGING + offset, part, count ) ) return BAD_FLASH;
	sha256_add( &staged, (const void *)( FLASH_STAGING + offset ), count );
	position += count;
	return GOOD;
}

// In RAM: from flash it stops Bluetooth for 0.9 s, and the answer to the last command often did not get out before the restart.
__HIGH_CODE __attribute__((noinline)) static int contains( const uint8_t * image, const char * text, uint32_t size )
{
	for( uint32_t i = 0; i + size <= length; i++ ) if( image[i] == text[0] && !memcmp( image + i, text, size ) ) return 1;
	return 0;
}

static int finish( int * restart )
{
	const uint8_t * image = (const uint8_t *)FLASH_STAGING;
	uint8_t got[32];
	if( !length || position != length ) return BAD_ORDER;
	sha256_end( &staged, got );
	position = 0; // the hash is used up
	if( memcmp( got, hash, 32 ) ) return BAD_HASH;
	if( !contains( image, kind_programmer, sizeof(kind_programmer) ) ||
	    !contains( image, kind_dongle, sizeof(kind_dongle) ) ) return WRONG_KIND;
	const struct update u = { UPDATE_MAGIC, length, ~length };
	if( flash_erase_sector( FLASH_UPDATE ) || flash_write( FLASH_UPDATE, &u, sizeof(u) ) ) return BAD_FLASH;
	*restart = 1; // the boot stub does the rest
	return GOOD;
}

int ota_command( const uint8_t * command, int len, uint8_t * status, int * restart )
{
	if( len < 7 || command[0] != 0xfe || command[1] < OTA_BEGIN || command[1] > OTA_BEGIN + 2 ) return 0;
	if( command[1] == OTA_BEGIN ) *status = begin( command + 2, len - 2 );
	else if( command[1] == OTA_BEGIN + 1 ) *status = data( command + 2, len - 2 );
	else *status = finish( restart );
	return 1;
}
