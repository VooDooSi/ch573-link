#include "ch32fun.h"
#include <string.h>
#include "flash.h"
#include "settings.h"

#define MAGIC              0x6b657932
#define MAGIC_1_0          0x6b657931

static struct settings
{
	uint32_t magic;
	int32_t selected;
	struct peer peers[PEERS]; // of the dongle
	struct peer own; // of the programmer
	uint8_t dongle;
	uint8_t check[8];
} __attribute__((aligned(4))) s;

int settings_dongle;

static void checksum( const void * data, int len, uint8_t out[8] )
{
	struct sha256 h;
	uint8_t full[32];
	sha256_init( &h );
	sha256_add( &h, data, len );
	sha256_end( &h, full );
	memcpy( out, full, 8 );
}

static int valid( const void * data, int len, const uint8_t * stored )
{
	uint8_t check[8];
	checksum( data, len, check );
	return !memcmp( check, stored, 8 );
}

// Firmware 1.0 was separate for each role: magic, selected, 8 peers (dongle) or 1 (programmer), check.
static void load_1_0( const uint8_t * flash )
{
	const int head = offsetof( struct settings, peers ), dongle = head + sizeof(s.peers), programmer = head + sizeof(struct peer);
	int32_t selected;
	memcpy( &selected, flash + 4, 4 );
	if( valid( flash, dongle, flash + dongle ) && selected >= 0 && selected < PEERS )
	{
		s.selected = selected;
		memcpy( s.peers, flash + head, sizeof(s.peers) );
		s.dongle = 1;
	}
	else if( valid( flash, programmer, flash + programmer ) ) memcpy( &s.own, flash + head, sizeof(s.own) );
}

void settings_load( void )
{
	const uint8_t * flash = (const uint8_t *)FLASH_SETTINGS;
	memcpy( &s, flash, sizeof(s) );
	if( s.magic != MAGIC || s.selected < 0 || s.selected >= PEERS || !valid( &s, offsetof( struct settings, check ), s.check ) )
	{
		int old = s.magic == MAGIC_1_0;
		memset( &s, 0, sizeof(s) );
		if( old ) load_1_0( flash ); // the next change saves it in the new form
	}
	settings_dongle = s.dongle != 0;
}

static int save( void )
{
	s.magic = MAGIC;
	checksum( &s, offsetof( struct settings, check ), s.check );
	return !flash_erase_sector( FLASH_SETTINGS ) && !flash_write( FLASH_SETTINGS, &s, sizeof(s) );
}

const struct peer * settings_peer( void )
{
	const struct peer * p = settings_dongle ? &s.peers[s.selected] : &s.own;
	return p->name[0] ? p : 0;
}

int settings_set_role( int dongle )
{
	s.dongle = dongle;
	return save();
}

int settings_set_own( const struct peer * p )
{
	s.own = *p;
	return save();
}

static int hex( char c )
{
	if( c >= '0' && c <= '9' ) return c - '0';
	if( c >= 'a' && c <= 'f' ) return c - 'a' + 10;
	return -1;
}

static int name_char( char c ) { return ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) || c == '-'; }

// "name" or "name:key", the key as 32 lower case hex digits
static int parse( const char * p, int len, int with_key, struct peer * out )
{
	int n = 0;
	memset( out, 0, sizeof(*out) );
	for( ; n < len && p[n] != ':'; n++ )
	{
		char c = p[n];
		if( n == NAME_MAX || !name_char( c ) ) return 0;
		out->name[n] = c;
	}
	if( !n || !with_key ) return n && n == len;
	if( len != n + 1 + 2 * KEY_LEN ) return 0;
	for( int i = 0; i < KEY_LEN; i++ )
	{
		int high = hex( p[n + 1 + 2 * i] ), low = hex( p[n + 2 + 2 * i] );
		if( high < 0 || low < 0 ) return 0;
		out->key[i] = high << 4 | low;
	}
	return 1;
}

static int starts( const char * command, int len, const char * word )
{
	int n = strlen( word );
	return len >= n && !memcmp( command, word, n ) ? n : 0;
}

static int answer( char * reply, const char * text )
{
	strcpy( reply, text );
	return strlen( text );
}

static int find( const char * name )
{
	for( int i = 0; i < PEERS; i++ ) if( !strcmp( s.peers[i].name, name ) ) return i;
	return -1;
}

// Its place, or that of a free one; -1: full
static int place( const struct peer * p )
{
	int i = find( p->name );
	return i < 0 ? find( "" ) : i;
}

int settings_add( const struct peer * p )
{
	int n = 0, i = place( p );
	while( n < NAME_MAX && name_char( p->name[n] ) ) n++;
	if( !n || p->name[n] || i < 0 ) return 0;
	s.peers[i] = *p;
	s.selected = i;
	return save();
}

static int dongle_command( const char * command, int len, char * reply, const char * link_state, int * changed )
{
	struct peer p;
	int n, i;
	if( ( n = starts( command, len, "add:" ) ) )
	{
		if( !parse( command + n, len - n, 1, &p ) ) return answer( reply, "ERROR: add:<name>:<32 hex digits>, name of a-z 0-9 -, up to 16" );
		i = place( &p );
		if( i < 0 ) return answer( reply, "ERROR: full, delete one first" );
		int none = !settings_peer();
		s.peers[i] = p;
		if( none ) s.selected = i;
		*changed = i == s.selected;
	}
	else if( ( n = starts( command, len, "del:" ) ) || ( n = starts( command, len, "use:" ) ) )
	{
		if( !parse( command + n, len - n, 0, &p ) || ( i = find( p.name ) ) < 0 ) return answer( reply, "ERROR: this name is not in the dongle" );
		*changed = ( i == s.selected ) == ( command[0] == 'd' );
		if( command[0] == 'd' ) memset( &s.peers[i], 0, sizeof(p) );
		else if( i == s.selected ) return answer( reply, "OK" ); // spares the flash
		else s.selected = i;
	}
	else if( len == 4 && starts( command, len, "list" ) )
	{
		char * r = reply + answer( reply, "dongle " LINK_VERSION );
		for( i = 0; i < PEERS; i++ )
		{
			if( !s.peers[i].name[0] ) continue;
			r += answer( r, i == s.selected ? "\n*" : "\n" );
			r += answer( r, s.peers[i].name );
			if( i != s.selected ) continue;
			r += answer( r, " " );
			r += answer( r, link_state );
		}
		return r - reply;
	}
	else return -1;
	return answer( reply, save() ? "OK" : "ERROR: flash" );
}

static int programmer_command( const char * command, int len, char * reply, int * changed )
{
	int n;
	if( ( n = starts( command, len, "set:" ) ) )
	{
		struct peer p;
		if( !parse( command + n, len - n, 1, &p ) ) return answer( reply, "ERROR: set:<name>:<32 hex digits>, name of a-z 0-9 -, up to 16" );
		s.own = p;
	}
	else if( len == 5 && starts( command, len, "clear" ) ) memset( &s.own, 0, sizeof(s.own) );
	else if( len == 4 && starts( command, len, "list" ) )
	{
		n = answer( reply, "programmer " LINK_VERSION " " );
		return n + answer( reply + n, s.own.name[0] ? s.own.name : "-" );
	}
	else return -1;
	*changed = 1;
	return answer( reply, save() ? "OK" : "ERROR: flash" );
}

int settings_command( const char * command, int len, char * reply, const char * link_state, int * changed, int * restart )
{
	int n = starts( command, len, "role:" );
	if( len == 3 && starts( command, len, "key" ) ) // USB only, like everything here
	{
		const struct peer * p = settings_peer();
		if( !p ) return answer( reply, "ERROR: no key" );
		n = answer( reply, p->name );
		reply[n++] = ' ';
		for( int i = 0; i < 2 * KEY_LEN; i++ ) reply[n++] = "0123456789abcdef"[p->key[i / 2] >> ( i & 1 ? 0 : 4 ) & 15];
		return n;
	}
	if( !n ) return settings_dongle ? dongle_command( command, len, reply, link_state, changed ) : programmer_command( command, len, reply, changed );
	int dongle = len == n + 6 && starts( command + n, len - n, "dongle" );
	if( !dongle && !( len == n + 10 && starts( command + n, len - n, "programmer" ) ) ) return answer( reply, "ERROR: role:programmer or role:dongle" );
	if( dongle == settings_dongle ) return answer( reply, "OK" ); // no restart
	if( !settings_set_role( dongle ) ) return answer( reply, "ERROR: flash" );
	*restart = 1;
	return answer( reply, "OK" );
}
