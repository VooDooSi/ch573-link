// The funprog protocol over Bluetooth LE: one service, commands are written to one characteristic, replies are notified
// on the other. Both directions carry frames of a 16-bit little-endian length and that many bytes, cut into packets of
// at most MTU - 3 bytes. The first frame is the hello of the host, the reply that of the programmer; all later ones are a
// tag and what a HID report holds over USB (common/secure.h).

#include "ch32fun.h"
#include <string.h>
#include "CH57xBLE_LIB.h"
#include "ble_lib.h"
#include "ble.h"
#include "flash.h"
#include "settings.h"
#include "pair.h"

#define DEVICE_NAME        "CH573 programmer"
#define PERIPHERAL_MAX_CONNECTION 1
#define EVENT_START        1
#define EVENT_FAST         4
#define EVENT_AUTH         8
#define AUTH_TIMEOUT_MS    5000 // a stranger must not keep the only connection

static uint8_t task;
static int enabled;
static uint16_t conn = INVALID_CONNHANDLE;
static uint16_t conn_interval;

static int rx_len;
static int tx_len, tx_pos;

static enum { NEW, GREETED, TRUSTED, PAIRING } trust;
static int open; // for pairing
static uint8_t mask[KEY_LEN];

////////////////////////////////////////////////////////////////
// Service
////////////////////////////////////////////////////////////////

static const uint8_t service_uuid[] = UUID( 1 );
static const uint8_t command_uuid[] = UUID( 2 );
static const uint8_t reply_uuid[] = UUID( 3 );
static const gattAttrType_t service_type = { ATT_UUID_SIZE, service_uuid };
static uint8_t command_props = GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP;
static uint8_t reply_props = GATT_PROP_NOTIFY;
static uint8_t none;
static gattCharCfg_t reply_cfg[PERIPHERAL_MAX_CONNECTION];

enum { AT_SERVICE, AT_COMMAND_DECL, AT_COMMAND, AT_REPLY_DECL, AT_REPLY, AT_REPLY_CFG };
static gattAttribute_t table[] = {
	[AT_SERVICE] =      { { ATT_BT_UUID_SIZE, primaryServiceUUID }, GATT_PERMIT_READ, 0, (uint8_t *)&service_type },
	[AT_COMMAND_DECL] = { { ATT_BT_UUID_SIZE, characterUUID }, GATT_PERMIT_READ, 0, &command_props },
	[AT_COMMAND] =      { { ATT_UUID_SIZE, command_uuid }, GATT_PERMIT_WRITE, 0, &none },
	[AT_REPLY_DECL] =   { { ATT_BT_UUID_SIZE, characterUUID }, GATT_PERMIT_READ, 0, &reply_props },
	[AT_REPLY] =        { { ATT_UUID_SIZE, reply_uuid }, 0, 0, &none },
	[AT_REPLY_CFG] =    { { ATT_BT_UUID_SIZE, clientCharCfgUUID }, GATT_PERMIT_READ | GATT_PERMIT_WRITE, 0, (uint8_t *)reply_cfg },
};

static int frame_len( void ) { return rx_len < 2 ? FRAME_MAX : 2 + ( rx[0] | rx[1] << 8 ); }

static bStatus_t on_write( uint16_t handle, gattAttribute_t * attr, uint8_t * data, uint16_t len, uint16_t offset, uint8_t method )
{
	if( attr == &table[AT_REPLY_CFG] )
	{
		rx_len = tx_len = 0; // a new host starts with a new frame
		trust = NEW;
		return GATTServApp_ProcessCCCWriteReq( handle, attr, data, len, offset, GATT_CLIENT_CFG_NOTIFY );
	}
	if( attr != &table[AT_COMMAND] ) return ATT_ERR_ATTR_NOT_FOUND;
	if( offset ) return ATT_ERR_ATTR_NOT_LONG;
	if( rx_len >= 2 && rx_len >= frame_len() ) return ATT_ERR_UNLIKELY; // the last command is not answered yet
	if( rx_len + len > FRAME_MAX ) { rx_len = 0; return ATT_ERR_INVALID_VALUE_SIZE; }
	memcpy( rx + rx_len, data, len );
	rx_len += len;
	if( rx_len >= 2 && ( frame_len() > FRAME_MAX || frame_len() < 3 || rx_len > frame_len() ) )
	{
		rx_len = 0;
		return ATT_ERR_INVALID_VALUE;
	}
	return SUCCESS;
}

static bStatus_t on_read( uint16_t handle, gattAttribute_t * attr, uint8_t * data, uint16_t * len, uint16_t offset, uint16_t max, uint8_t method )
{
	*len = 0;
	return ATT_ERR_READ_NOT_PERMITTED;
}

static gattServiceCBs_t service_cbs = { on_read, on_write, NULL };

////////////////////////////////////////////////////////////////
// Connection
////////////////////////////////////////////////////////////////

static void on_state( gapRole_States_t state, gapRoleEvent_t * event )
{
	if( event->gap.opcode == GAP_LINK_ESTABLISHED_EVENT && state == GAPROLE_CONNECTED )
	{
		conn = event->linkCmpl.connectionHandle;
		conn_interval = event->linkCmpl.connInterval;
		rx_len = tx_len = 0;
		trust = NEW;
		tmos_start_task( task, EVENT_AUTH, MS1_TO_SYSTEM_TIME( AUTH_TIMEOUT_MS ) );
		tmos_start_task( task, EVENT_FAST, MS1_TO_SYSTEM_TIME( 500 ) );
	}
	else if( event->gap.opcode == GAP_LINK_TERMINATED_EVENT )
	{
		conn = INVALID_CONNHANDLE;
		rx_len = tx_len = 0;
		trust = NEW;
		tmos_stop_task( task, EVENT_AUTH );
		GATTServApp_InitCharCfg( event->linkTerminate.connectionHandle, reply_cfg );
		uint8_t on = TRUE;
		GAPRole_SetParameter( GAPROLE_ADVERT_ENABLED, sizeof(on), &on );
	}
}

static gapRolesCBs_t role_cbs = { on_state, NULL, NULL };
static gapBondCBs_t bond_cbs = { NULL, NULL };

static uint16_t on_event( uint8_t id, uint16_t events )
{
	if( events & SYS_EVENT_MSG )
	{
		uint8_t * msg = tmos_msg_receive( id );
		if( msg ) tmos_msg_deallocate( msg );
		return events ^ SYS_EVENT_MSG;
	}
	if( events & EVENT_START )
	{
		GAPRole_PeripheralStartDevice( id, &bond_cbs, &role_cbs );
		return events ^ EVENT_START;
	}
	if( events & EVENT_FAST )
	{
		// Every command waits for its reply, so the connection interval sets the speed: ask for 7.5 - 15 ms.
		if( conn != INVALID_CONNHANDLE && conn_interval > 12 ) GAPRole_PeripheralConnParamUpdateReq( conn, 6, 12, 0, 400, id );
		return events ^ EVENT_FAST;
	}
	if( events & EVENT_AUTH )
	{
		if( conn != INVALID_CONNHANDLE && trust != TRUSTED ) GAPRole_TerminateLink( conn );
		return events ^ EVENT_AUTH;
	}
	return 0;
}

////////////////////////////////////////////////////////////////
// Library
////////////////////////////////////////////////////////////////

// Name and state, again after every change.
static void announce( void )
{
	static uint8_t advert[] = { 2, GAP_ADTYPE_FLAGS, GAP_ADTYPE_FLAGS_GENERAL | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,
		17, GAP_ADTYPE_128BIT_COMPLETE, 0 };
	static const uint8_t mark[] = { 4, GAP_ADTYPE_MANUFACTURER_SPECIFIC, PAIR_MARK };
	static uint8_t advert_data[5 + 16 + sizeof(mark)], scan_rsp[2 + NAME_MAX], name[GAP_DEVICE_NAME_LEN];
	const char * own = settings_peer() ? settings_peer()->name : DEVICE_NAME;
	int own_len = strlen( own );
	memcpy( advert_data, advert, 5 );
	memcpy( advert_data + 5, service_uuid, 16 );
	memcpy( advert_data + 5 + 16, mark, sizeof(mark) );
	scan_rsp[0] = own_len + 1;
	scan_rsp[1] = GAP_ADTYPE_LOCAL_NAME_COMPLETE;
	memcpy( scan_rsp + 2, own, own_len );
	GAPRole_SetParameter( GAPROLE_SCAN_RSP_DATA, own_len + 2, scan_rsp );
	GAPRole_SetParameter( GAPROLE_ADVERT_DATA, sizeof(advert_data) - ( open ? 0 : sizeof(mark) ), advert_data );
	memset( name, 0, sizeof(name) );
	memcpy( name, own, own_len );
	GGS_SetParameter( GGS_DEVICE_NAME_ATT, sizeof(name), name );
}

void ble_init( void )
{
	if( !ble_lib_init( PERIPHERAL_MAX_CONNECTION ) ) return; // USB still works

	GAPRole_PeripheralInit();
	task = TMOS_ProcessEventRegister( on_event );

	uint8_t on = TRUE;
	GAPRole_SetParameter( GAPROLE_ADVERT_ENABLED, sizeof(on), &on );
	GAP_SetParamValue( TGAP_DISC_ADV_INT_MIN, 160 ); // 100 ms
	GAP_SetParamValue( TGAP_DISC_ADV_INT_MAX, 160 );

	GGS_AddService( GATT_ALL_SERVICES );
	GATTServApp_AddService( GATT_ALL_SERVICES );
	announce();
	GATTServApp_InitCharCfg( INVALID_CONNHANDLE, reply_cfg );
	GATTServApp_RegisterService( table, GATT_NUM_ATTRS( table ), GATT_MAX_ENCRYPT_KEY_SIZE, &service_cbs );

	tmos_set_event( task, EVENT_START );
	enabled = 1;
}

static void send_reply( void )
{
	int len = tx_len - tx_pos, max = ATT_GetMTU( conn ) - 3;
	if( len > max ) len = max;
	attHandleValueNoti_t noti;
	noti.pValue = GATT_bm_alloc( conn, ATT_HANDLE_VALUE_NOTI, len, NULL, 0 );
	if( !noti.pValue ) return; // no buffer now, try again in the next round
	noti.handle = table[AT_REPLY].handle;
	noti.len = len;
	memcpy( noti.pValue, tx + tx_pos, len );
	if( GATT_Notification( conn, &noti, FALSE ) != SUCCESS )
	{
		GATT_bm_free( (gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI );
		return;
	}
	tx_pos += len;
	if( tx_pos == tx_len ) tx_len = 0;
}

void ble_poll( void )
{
	if( !enabled ) return;
	TMOS_SystemProcess();
	if( tx_len && conn != INVALID_CONNHANDLE ) send_reply();
}

static void queue( int len )
{
	tx[0] = len;
	tx[1] = len >> 8;
	tx_pos = 0;
	tx_len = len + 2;
	rx_len = 0;
}

static void greet( const uint8_t * host )
{
	const struct peer * own = settings_peer();
	tx[2] = HELLO;
	if( !own ) { queue( 1 ); return; } // no key yet: there is nothing it could trust
	secure_nonce( tx + 3 );
	session_proof( own->key, host, tx + 3, tx + 3 + NONCE_LEN );
	session_start( &session, own->key, host, tx + 3 );
	trust = GREETED;
	queue( 1 + NONCE_LEN + PROOF_LEN );
}

void ble_pair( int now )
{
	if( now == open || !enabled ) return;
	open = now;
	if( open && conn != INVALID_CONNHANDLE ) GAPRole_TerminateLink( conn ); // it is not advertised while it is connected
	announce();
}

static void pair_hello( const uint8_t * host )
{
	tx[2] = PAIR;
	if( !open ) { queue( 1 ); return; }
	secure_seed( host + 32, 16 );
	if( !pair_derive( host, 0, &session, mask ) ) { rx_len = 0; GAPRole_TerminateLink( conn ); return; }
	memcpy( tx + 3, pair_public(), 32 );
	trust = PAIRING;
	queue( 1 + 32 );
}

// Hands the key over. A programmer without one makes it now.
static void pair_key( void )
{
	struct peer own;
	if( settings_peer() ) own = *settings_peer();
	else
	{
		memset( &own, 0, sizeof(own) );
		memcpy( own.name, "ch573-", 6 );
		factory_id( own.name + 6 );
		secure_nonce( own.key );
		if( !settings_set_own( &own ) ) { rx_len = 0; GAPRole_TerminateLink( conn ); return; }
	}
	uint8_t * answer = tx + 2 + TAG_LEN;
	memcpy( answer, own.name, NAME_MAX );
	for( int i = 0; i < KEY_LEN; i++ ) answer[NAME_MAX + i] = own.key[i] ^ mask[i];
	session_tag( &session, 'R', answer, NAME_MAX + KEY_LEN, tx + 2 );
	trust = NEW;
	queue( TAG_LEN + NAME_MAX + KEY_LEN );
	pair_done();
}

uint8_t * ble_request( int * len )
{
	if( rx_len < 2 || rx_len < frame_len() ) return 0;
	uint8_t * data = rx + 2, tag[TAG_LEN];
	int data_len = rx_len - 2;
	if( trust == NEW && data_len == PAIR_HELLO_LEN && data[0] == PAIR )
	{
		pair_hello( data + 1 );
		return 0;
	}
	if( trust == NEW && !open && data_len == 1 + NONCE_LEN && data[0] == HELLO ) // while open only for pairing
	{
		greet( data + 1 );
		return 0;
	}
	data += TAG_LEN;
	data_len -= TAG_LEN;
	if( trust != NEW && data_len > 0 ) session_tag( &session, 'C', data, data_len, tag );
	if( trust == NEW || data_len <= 0 || !secure_equal( tag, rx + 2, TAG_LEN ) )
	{
		rx_len = 0;
		trust = NEW;
		GAPRole_TerminateLink( conn );
		return 0;
	}
	if( trust == PAIRING )
	{
		if( open && data_len == 1 && data[0] == PAIR ) pair_key();
		else
		{
			rx_len = 0;
			trust = NEW;
			GAPRole_TerminateLink( conn );
		}
		return 0;
	}
	trust = TRUSTED;
	// Padded like a HID report: a final read needs an end mark, and the dongle leaves out the 0xff at the end.
	memset( data + data_len, 0xff, rx + sizeof(rx) - ( data + data_len ) );
	*len = rx + sizeof(rx) - 2 - data;
	return data;
}

void ble_reply( const uint8_t * data, int len )
{
	if( trust != TRUSTED ) { rx_len = 0; return; } // the link was lost meanwhile
	memcpy( tx + 2 + TAG_LEN, data, len );
	session_tag( &session, 'R', data, len, tx + 2 );
	session.count++;
	queue( TAG_LEN + len );
}
