// Bluetooth LE central for the service of the programmer (ble.c).
// Connects only to the programmer with the selected name, and only when both prove that they have its key.

#include "ch32fun.h"
#include <string.h>
#include "CH57xBLE_LIB.h"
#include "ble_lib.h"
#include "ble_central.h"
#include "settings.h"
#include "pair.h"

#define EVENT_START        1
#define EVENT_TIMEOUT      2 // connecting and setting up must not hang
#define SETUP_TIMEOUT_MS   3000
#define CONNECTIONS        ( 1 << 2 ) // one, as central
#define INTERVAL           6 // 7.5 ms, the shortest: every command waits for its reply
// Attribute table of the service, counted from its first handle
#define COMMAND_VALUE      2
#define REPLY_VALUE        4
#define REPLY_CFG          5

static uint8_t task;
static int enabled, wanted;
static enum { OFFLINE, SCANNING, CONNECTING, SETUP, HELLO_SENT, LINKED } state;
static const char * trouble = "not connected"; // for minichlink -X list
static uint16_t conn = INVALID_CONNHANDLE;
static uint16_t service; // first handle
static uint8_t peer[B_ADDR_LEN], peer_type;
static int peer_found;
static int open, others, paired; // for pairing; more than one programmer is open; the hello is answered
static uint8_t mask[KEY_LEN];

static int rx_len;
static int tx_len, tx_pos;
static uint8_t nonce[NONCE_LEN];

static uint8_t service_uuid[] = UUID( 1 );

static void scan( void )
{
	if( state != OFFLINE || !( open || ( wanted && settings_peer() ) ) ) return;
	peer_found = others = 0;
	if( GAPRole_CentralStartDiscovery( DEVDISC_MODE_ALL, TRUE, FALSE ) == SUCCESS ) state = SCANNING;
}

// The name is in the scan response.
static int is_selected( const uint8_t * data, int len )
{
	const struct peer * p = settings_peer();
	int n = p ? strlen( p->name ) : 0;
	for( int i = 0; n && i + 1 < len && data[i]; i += data[i] + 1 )
	{
		if( data[i] == n + 1 && i + 2 + n <= len && data[i + 1] == GAP_ADTYPE_LOCAL_NAME_COMPLETE &&
		    !memcmp( data + i + 2, p->name, n ) ) return 1;
	}
	return 0;
}

static int is_open( const uint8_t * data, int len )
{
	static const uint8_t mark[] = { 4, GAP_ADTYPE_MANUFACTURER_SPECIFIC, PAIR_MARK };
	for( int i = 0; i + 1 < len && data[i]; i += data[i] + 1 )
		if( i + (int)sizeof(mark) <= len && !memcmp( data + i, mark, sizeof(mark) ) ) return 1;
	return 0;
}

static void drop( void )
{
	GAPRole_TerminateLink( state == CONNECTING ? GAP_CONNHANDLE_INIT : conn );
}

static void on_event_gap( gapRoleEvent_t * event )
{
	switch( event->gap.opcode )
	{
	case GAP_DEVICE_INFO_EVENT:
		if( state != SCANNING ) break;
		if( open )
		{
			// Look to the end of the scan: with two open programmers it is not clear which one is meant.
			if( !is_open( event->deviceInfo.pEvtData, event->deviceInfo.dataLen ) ) break;
			if( peer_found && memcmp( peer, event->deviceInfo.addr, sizeof(peer) ) ) others = 1;
		}
		else if( peer_found || !is_selected( event->deviceInfo.pEvtData, event->deviceInfo.dataLen ) ) break;
		memcpy( peer, event->deviceInfo.addr, sizeof(peer) );
		peer_type = event->deviceInfo.addrType;
		peer_found = 1;
		if( !open ) GAPRole_CentralCancelDiscovery();
		break;
	case GAP_DEVICE_DISCOVERY_EVENT: // the scan ended
		if( state != SCANNING ) break;
		state = OFFLINE;
		if( others ) trouble = "more than one programmer is open for pairing";
		else if( !peer_found ) trouble = open ? "waits for an open programmer" : "not found";
		if( peer_found && !others && ( open || wanted ) && GAPRole_CentralEstablishLink( FALSE, FALSE, peer_type, peer ) == SUCCESS )
		{
			state = CONNECTING;
			tmos_start_task( task, EVENT_TIMEOUT, MS1_TO_SYSTEM_TIME( SETUP_TIMEOUT_MS ) );
		}
		break; // otherwise link_poll() scans again
	case GAP_LINK_ESTABLISHED_EVENT:
		if( event->gap.hdr.status != SUCCESS )
		{
			state = OFFLINE;
			break;
		}
		conn = event->linkCmpl.connectionHandle;
		service = 0;
		rx_len = tx_len = paired = 0;
		state = SETUP;
		attExchangeMTUReq_t req = { .clientRxMTU = 127 };
		if( GATT_ExchangeMTU( conn, &req, task ) != SUCCESS ) drop();
		break;
	case GAP_LINK_TERMINATED_EVENT:
		if( state != SETUP && state != LINKED && state != HELLO_SENT ) trouble = "connecting failed";
		conn = INVALID_CONNHANDLE;
		rx_len = tx_len = 0;
		state = OFFLINE;
		break;
	}
}

static void queue( int len )
{
	rx_len = 0;
	tx[0] = len;
	tx[1] = len >> 8;
	tx_pos = 0;
	tx_len = len + 2;
}

static int complete( void ) { return rx_len >= 2 && rx_len >= 2 + ( rx[0] | rx[1] << 8 ); }

static void on_hello( void )
{
	const struct peer * p = settings_peer();
	uint8_t proof[PROOF_LEN];
	if( rx_len == 2 + 1 ) trouble = "has no key";
	else if( p && rx_len == 2 + 1 + NONCE_LEN + PROOF_LEN )
	{
		session_proof( p->key, nonce, rx + 3, proof );
		if( secure_equal( proof, rx + 3 + NONCE_LEN, PROOF_LEN ) )
		{
			session_start( &session, p->key, nonce, rx + 3 );
			tmos_stop_task( task, EVENT_TIMEOUT );
			trouble = "not connected";
			rx_len = 0;
			state = LINKED;
			return;
		}
		trouble = "has another key";
	}
	else trouble = "has old firmware";
	link_close(); // the next minichlink tries again
}

// The exchange of pair.h
static void on_pair( void )
{
	struct peer p = { 0 };
	uint8_t tag[TAG_LEN];
	const uint8_t * data = rx + 2 + TAG_LEN;
	if( !paired && rx_len == 2 + 1 + 32 && rx[2] == PAIR && pair_derive( rx + 3, 1, &session, mask ) )
	{
		static const uint8_t ready = PAIR;
		paired = 1;
		link_send( &ready, 1 );
		return;
	}
	if( paired && rx_len == 2 + TAG_LEN + NAME_MAX + KEY_LEN )
	{
		session_tag( &session, 'R', data, NAME_MAX + KEY_LEN, tag );
		if( secure_equal( tag, rx + 2, TAG_LEN ) )
		{
			memcpy( p.name, data, NAME_MAX );
			for( int i = 0; i < KEY_LEN; i++ ) p.key[i] = data[NAME_MAX + i] ^ mask[i];
			if( settings_add( &p ) )
			{
				trouble = "not connected";
				pair_done(); // link_pair() connects again, with the key
				return;
			}
			trouble = "no room for one more programmer";
		}
	}
	rx_len = 0;
	drop();
	state = SETUP;
}

static int subscribe( void )
{
	attWriteReq_t req = { .handle = service + REPLY_CFG, .len = 2 };
	req.pValue = GATT_bm_alloc( conn, ATT_WRITE_REQ, req.len, NULL, 0 );
	if( !req.pValue ) return 0;
	req.pValue[0] = GATT_CLIENT_CFG_NOTIFY;
	req.pValue[1] = 0;
	if( GATT_WriteCharValue( conn, &req, task ) == SUCCESS ) return 1;
	GATT_bm_free( (gattMsg_t *)&req, ATT_WRITE_REQ );
	return 0;
}

// Setup goes: MTU, find the service, switch its notifications on.
static void on_gatt( gattMsgEvent_t * e )
{
	int error = e->method == ATT_ERROR_RSP;
	if( e->method == ATT_HANDLE_VALUE_NOTI )
	{
		attHandleValueNoti_t * noti = &e->msg.handleValueNoti;
		if( ( state != LINKED && state != HELLO_SENT ) || noti->handle != service + REPLY_VALUE ) return;
		if( rx_len + noti->len > FRAME_MAX ) { drop(); return; }
		memcpy( rx + rx_len, noti->pValue, noti->len );
		rx_len += noti->len;
	}
	else if( state != SETUP ) return;
	else if( e->method == ATT_EXCHANGE_MTU_RSP || ( error && e->msg.errorRsp.reqOpcode == ATT_EXCHANGE_MTU_REQ ) )
	{
		if( GATT_DiscPrimaryServiceByUUID( conn, service_uuid, sizeof(service_uuid), task ) != SUCCESS ) drop();
	}
	else if( e->method == ATT_FIND_BY_TYPE_VALUE_RSP || ( error && e->msg.errorRsp.reqOpcode == ATT_FIND_BY_TYPE_VALUE_REQ ) )
	{
		if( !error && e->msg.findByTypeValueRsp.numInfo ) service = ATT_ATTR_HANDLE( e->msg.findByTypeValueRsp.pHandlesInfo, 0 );
		if( ( error || e->hdr.status == bleProcedureComplete ) && ( !service || !subscribe() ) ) drop();
	}
	else if( e->method == ATT_WRITE_RSP )
	{
		state = HELLO_SENT;
		if( open )
		{
			tx[2] = PAIR;
			memcpy( tx + 3, pair_public(), 32 );
			secure_nonce( tx + 3 + 32 );
			queue( PAIR_HELLO_LEN );
			return;
		}
		tx[2] = HELLO;
		secure_nonce( nonce );
		memcpy( tx + 3, nonce, NONCE_LEN );
		queue( 1 + NONCE_LEN );
	}
	else if( error ) drop();
}

static void on_rssi( uint16_t handle, int8_t rssi ) { }
static void on_length( uint16_t handle, uint16_t max_tx, uint16_t max_rx ) { }
static gapCentralRoleCB_t role_cbs = { on_rssi, on_event_gap, on_length };
static gapBondCBs_t bond_cbs = { NULL, NULL };

static uint16_t on_event( uint8_t id, uint16_t events )
{
	if( events & SYS_EVENT_MSG )
	{
		uint8_t * msg = tmos_msg_receive( id );
		if( msg )
		{
			if( ( (tmos_event_hdr_t *)msg )->event == GATT_MSG_EVENT )
			{
				gattMsgEvent_t * e = (gattMsgEvent_t *)msg;
				on_gatt( e );
				GATT_bm_free( &e->msg, e->method );
			}
			tmos_msg_deallocate( msg );
		}
		return events ^ SYS_EVENT_MSG;
	}
	if( events & EVENT_START )
	{
		GAPRole_CentralStartDevice( id, &bond_cbs, &role_cbs );
		return events ^ EVENT_START;
	}
	if( events & EVENT_TIMEOUT )
	{
		if( state == CONNECTING || state == SETUP || state == HELLO_SENT ) drop();
		return events ^ EVENT_TIMEOUT;
	}
	return 0;
}

void link_init( void )
{
	if( !ble_lib_init( CONNECTIONS ) ) return;
	GAPRole_CentralInit();
	task = TMOS_ProcessEventRegister( on_event );
	GAP_SetParamValue( TGAP_DISC_SCAN, 1600 ); // 1 s, then again
	GAP_SetParamValue( TGAP_CONN_EST_INT_MIN, INTERVAL );
	GAP_SetParamValue( TGAP_CONN_EST_INT_MAX, INTERVAL );
	GAP_SetParamValue( TGAP_CONN_EST_SUPERV_TIMEOUT, 200 ); // 2 s
	GATT_InitClient();
	GATT_RegisterForInd( task );
	tmos_set_event( task, EVENT_START );
	enabled = 1;
}

static void send_packet( void )
{
	int len = tx_len - tx_pos, max = ATT_GetMTU( conn ) - 3;
	if( len > max ) len = max;
	attWriteReq_t req = { .handle = service + COMMAND_VALUE, .len = len, .cmd = TRUE };
	req.pValue = GATT_bm_alloc( conn, ATT_WRITE_CMD, len, NULL, 0 );
	if( !req.pValue ) return; // no buffer now, try again in the next round
	memcpy( req.pValue, tx + tx_pos, len );
	if( GATT_WriteNoRsp( conn, &req ) != SUCCESS )
	{
		GATT_bm_free( (gattMsg_t *)&req, ATT_WRITE_CMD );
		return;
	}
	tx_pos += len;
	if( tx_pos == tx_len ) tx_len = 0;
}

void link_poll( void )
{
	if( !enabled ) return;
	TMOS_SystemProcess();
	scan();
	if( ( state == LINKED || state == HELLO_SENT ) && tx_len ) send_packet();
	if( state == HELLO_SENT && complete() )
	{
		if( open ) on_pair();
		else on_hello();
	}
}

void link_close( void )
{
	wanted = 0;
	if( state == SCANNING ) GAPRole_CentralCancelDiscovery();
	else if( state != OFFLINE ) drop();
	if( state == LINKED || state == HELLO_SENT ) state = SETUP; // no longer usable, until the terminated event
}

void link_open( void ) { wanted = 1; }

void link_pair( int now )
{
	if( now == open || !enabled ) return;
	link_close();
	peer_found = 0; // of the other kind
	open = now;
	if( !open ) wanted = 1; // the LED shows whether the key works
}

int link_ready( void ) { return state == LINKED; }

int link_failed( void ) { return !wanted || !settings_peer(); }

const char * link_state( void ) { return state == LINKED ? "connected" : trouble; }

void link_send( const uint8_t * data, int len )
{
	memcpy( tx + 2 + TAG_LEN, data, len );
	session_tag( &session, 'C', data, len, tx + 2 );
	queue( TAG_LEN + len );
}

uint8_t * link_reply( int * len )
{
	uint8_t tag[TAG_LEN];
	if( state != LINKED || !complete() ) return 0;
	*len = rx_len - 2 - TAG_LEN;
	if( *len >= 0 ) session_tag( &session, 'R', rx + 2 + TAG_LEN, *len, tag );
	if( *len < 0 || !secure_equal( tag, rx + 2, TAG_LEN ) )
	{
		link_close();
		return 0;
	}
	session.count++;
	rx_len = 0;
	return rx + 2 + TAG_LEN;
}
