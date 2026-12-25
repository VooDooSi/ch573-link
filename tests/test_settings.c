// The settings of firmware 1.0 (one for each role) must survive the update, and a change of the role must lose nothing.
//   gcc -Wall -Itests/host -Icommon tests/test_settings.c common/secure.c -o test_settings && ./test_settings
#include <stdio.h>
#include <string.h>
#include "flash.h"
static uint8_t sector[FLASH_SECTOR];
#undef FLASH_SETTINGS
#define FLASH_SETTINGS sector
#define flash_erase_sector( a ) ( memset( sector, 0xff, sizeof(sector) ), 0 )
#define flash_write( a, d, n ) ( memcpy( sector, d, n ), 0 )
#include "../common/settings.c"

static int failed;
#define CHECK( x ) do { if( !( x ) ) { failed++; printf( "line %d: %s\n", __LINE__, #x ); } } while( 0 )

static char reply[256];
static int changed, restart;
static const char * run( const char * command )
{
	changed = restart = 0;
	int n = settings_command( command, strlen( command ), reply, "state", &changed, &restart );
	reply[n < 0 ? 0 : n] = 0;
	return n < 0 ? "none" : reply;
}

// As firmware 1.0 stored it: magic, selected, peers, first 8 bytes of the SHA-256.
static void store_1_0( int peers, int selected, const struct peer * p )
{
	uint8_t * at = sector;
	uint32_t magic = 0x6b657931;
	memset( sector, 0xff, sizeof(sector) );
	memcpy( at, &magic, 4 );
	memcpy( at + 4, &selected, 4 );
	memcpy( at + 8, p, peers * sizeof(*p) );
	checksum( sector, 8 + peers * sizeof(*p), at + 8 + peers * sizeof(*p) );
}

#define K1 "000102030405060708090a0b0c0d0e0f"
#define K2 "101112131415161718191a1b1c1d1e1f"

// Every length around the padding, against the SHA-256 of Python: sha256 over the hashes of bytes( range( n ) ), n = 0 to 200
static void test_sha256( void )
{
	static const uint8_t want[8] = { 0x64, 0xef, 0x7c, 0x22, 0x9f, 0xce, 0x24, 0x08 };
	struct sha256 all, one;
	uint8_t data[200], out[32];
	for( int i = 0; i < 200; i++ ) data[i] = i;
	sha256_init( &all );
	for( int n = 0; n <= 200; n++ )
	{
		sha256_init( &one );
		sha256_add( &one, data, n / 3 );
		sha256_add( &one, data + n / 3, n - n / 3 );
		sha256_end( &one, out );
		sha256_add( &all, out, 32 );
	}
	sha256_end( &all, out );
	CHECK( !memcmp( out, want, 8 ) );
}

int main()
{
	test_sha256();
	memset( sector, 0xff, sizeof(sector) );
	settings_load();
	CHECK( !settings_dongle && !settings_peer() ); // a new module is a programmer without a key

	struct peer old[8] = { { "one", { 1, 2, 3 } }, { "two", { 4, 5, 6 } } };
	store_1_0( 1, 0, old );
	settings_load();
	CHECK( !settings_dongle && settings_peer() && !strcmp( settings_peer()->name, "one" ) && settings_peer()->key[2] == 3 );

	store_1_0( 8, 1, old );
	settings_load();
	CHECK( settings_dongle && settings_peer() && !strcmp( settings_peer()->name, "two" ) && settings_peer()->key[0] == 4 );
	CHECK( !strcmp( run( "list" ), "dongle " LINK_VERSION "\none\n*two state" ) );
	CHECK( !strcmp( run( "use:one" ), "OK" ) && changed ); // saved in the new form
	settings_load();
	CHECK( settings_dongle && !strcmp( settings_peer()->name, "one" ) );

	sector[20] ^= 1; // damaged
	settings_load();
	CHECK( !settings_dongle && !settings_peer() );
	store_1_0( 8, 1, old );
	sector[20] ^= 1;
	settings_load();
	CHECK( !settings_dongle && !settings_peer() );
	store_1_0( 8, 9, old ); // a selection that does not exist
	settings_load();
	CHECK( !settings_peer() );

	memset( sector, 0xff, sizeof(sector) );
	settings_load();
	CHECK( !strcmp( run( "set:me:" K1 ), "OK" ) && changed && !restart );
	CHECK( !strcmp( run( "role:programmer" ), "OK" ) && !restart );
	CHECK( !strncmp( run( "role:both" ), "ERROR", 5 ) && !restart );
	CHECK( !strncmp( run( "role:dongles" ), "ERROR", 5 ) && !restart );
	CHECK( !strcmp( run( "role:dongle" ), "OK" ) && restart && !settings_dongle ); // only after the reset
	settings_load();
	CHECK( settings_dongle && !settings_peer() );
	CHECK( !strcmp( run( "set:x:" K1 ), "none" ) );
	CHECK( !strcmp( run( "add:far:" K2 ), "OK" ) );
	CHECK( !strcmp( run( "role:programmer" ), "OK" ) && restart );
	settings_load();
	CHECK( !settings_dongle && !strcmp( settings_peer()->name, "me" ) && settings_peer()->key[15] == 15 );
	CHECK( !strcmp( run( "list" ), "programmer " LINK_VERSION " me" ) );
	CHECK( !strcmp( run( "clear" ), "OK" ) && !settings_peer() );
	run( "role:dongle" );
	settings_load();
	CHECK( settings_dongle && !strcmp( settings_peer()->name, "far" ) && settings_peer()->key[0] == 16 );
	CHECK( !strcmp( run( "boot" ), "none" ) );

	CHECK( !strcmp( run( "key" ), "far " K2 ) );
	CHECK( !strcmp( run( "use:far" ), "OK" ) );
	struct peer p = { "near", { 7 } };
	CHECK( settings_add( &p ) && !strcmp( settings_peer()->name, "near" ) );
	p.key[0] = 8; // again, with another key
	CHECK( settings_add( &p ) && settings_peer()->key[0] == 8 && !strcmp( run( "list" ), "dongle " LINK_VERSION "\nfar\n*near state" ) );
	struct peer bad = { "Bad\n" }, empty = { "" }, full = { "0123456789abcdef" };
	CHECK( !settings_add( &bad ) && !settings_add( &empty ) );
	full.name[16] = 'x'; // no end
	CHECK( !settings_add( &full ) );
	full.name[16] = 0;
	CHECK( settings_add( &full ) );
	for( int i = 0; i < 5; i++ ) { p.name[0] = 'a' + i; CHECK( settings_add( &p ) ); }
	p.name[0] = 'z';
	CHECK( !settings_add( &p ) && !strcmp( settings_peer()->name, "eear" ) ); // full: nothing changes
	settings_load();
	CHECK( !strcmp( settings_peer()->name, "eear" ) );
	run( "del:eear" );
	CHECK( !strncmp( run( "key" ), "ERROR", 5 ) );

	printf( "%d failed\n", failed );
	return failed != 0;
}
