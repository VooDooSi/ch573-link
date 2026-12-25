// Start of the WCH Bluetooth LE library, for the programmer and the dongle.

#include "ch32fun.h"
#include <string.h>
#include "CH57xBLE_LIB.h"
#include "ble_lib.h"
#include "flash.h"
#include "secure.h"

#define EVENT_LSI          1
#define LSI_PERIOD_MS      120000

__attribute__((aligned(4))) static uint32_t heap[7 * 1024 / 4];
__attribute__((aligned(4))) uint8_t rx[FRAME_MAX + 2];
uint8_t tx[FRAME_MAX];
struct session session;

// ch32fun has these registers only as they are on newer chips.
#define CH573_OSC_CAL_CTRL ( *(volatile uint8_t *)0x40001052 )
#define CH573_OSC_CNT_EN   0x01
#define CH573_OSC_CNT_HALT 0x02

static int wait_osc_halt( int halted )
{
	for( int i = 0; i < 100000; i++ ) if( !( CH573_OSC_CAL_CTRL & CH573_OSC_CNT_HALT ) == !halted ) return 1;
	return 0;
}

// Tune the internal 32 kHz oscillator, which times the radio events, against the crystal.
static int calibrate_lsi( void )
{
	const int want = 5 * ( ( FUNCONF_SYSTEM_CORE_CLOCK ) / 1000 ) / 32; // system clocks in 5 periods
	int tune = R16_INT32K_TUNE & 0xfff;
	SYS_SAFE_ACCESS( CH573_OSC_CAL_CTRL = CH573_OSC_CNT_EN; );
	for( int i = 0; i < 12; i++ )
	{
		if( !wait_osc_halt( 1 ) || !wait_osc_halt( 0 ) || !wait_osc_halt( 1 ) ) return 0;
		int diff = R16_OSC_CAL_CNT - want;
		if( diff >= -3 && diff <= 3 ) break; // 0.03 %
		tune += diff * 4 / 5;
		if( tune < 0 ) tune = 0;
		if( tune > 0xfff ) tune = 0xfff;
		SYS_SAFE_ACCESS( R16_INT32K_TUNE = tune; );
	}
	TMOS_Set32KTuneValue( tune, tune );
	return 1;
}

// The chip has no random number generator, but its 32 kHz RC oscillator jitters against the crystal.
static void seed_random( void )
{
	uint16_t sample[64];
	for( int i = 0; i < 64; i++ )
	{
		wait_osc_halt( 1 );
		wait_osc_halt( 0 );
		sample[i] = R16_OSC_CAL_CNT;
	}
	secure_seed( sample, sizeof(sample) );
}

static uint16_t on_event( uint8_t id, uint16_t events )
{
	if( events & EVENT_LSI )
	{
		calibrate_lsi();
		tmos_start_task( id, EVENT_LSI, MS1_TO_SYSTEM_TIME( LSI_PERIOD_MS ) );
		return events ^ EVENT_LSI;
	}
	return 0;
}

__attribute__((interrupt)) void BB_IRQHandler( void ) { BB_IRQLibHandler(); }
__attribute__((interrupt)) void LLE_IRQHandler( void ) { LLE_IRQLibHandler(); }

static uint32_t random_seed( void ) { return SysTick->CNTL; }

int ble_lib_init( int connections )
{
	__attribute__((aligned(4))) uint8_t mac[8];
	ch5xx_flash_cmd_get_rom_info( FACTORY_MAC, mac );
	bleConfig_t cfg;
	memset( &cfg, 0, sizeof(cfg) );
	cfg.MEMAddr = (uint32_t)heap;
	cfg.MEMLen = sizeof(heap);
	cfg.BufMaxLen = 131; // MTU 127: a 64-byte flash block with its command fits in one packet
	cfg.BufNumber = 5;
	cfg.TxNumEvent = 3;
	cfg.TxPower = LL_TX_POWEER_0_DBM;
	cfg.SelRTCClock = 1; // internal 32000 Hz
	cfg.ConnectNumber = connections;
	cfg.srandCB = random_seed;
	memcpy( cfg.MacAddr, mac, 6 );
	if( BLE_LibInit( &cfg ) != SUCCESS ) return 0;

	SYS_SAFE_ACCESS( R8_CK32K_CONFIG &= ~( RB_CLK_OSC32K_XT | RB_CLK_XT32K_PON ); );
	SYS_SAFE_ACCESS( R8_CK32K_CONFIG |= RB_CLK_INT32K_PON; );
	Delay_Ms( 2 );
	if( !calibrate_lsi() ) return 0;
	seed_random();
	SYS_SAFE_ACCESS( R32_RTC_TRIG = 0; R8_RTC_MODE_CTRL |= RB_RTC_LOAD_HI; );
	SYS_SAFE_ACCESS( R32_RTC_TRIG = 0; R8_RTC_MODE_CTRL |= RB_RTC_LOAD_LO; );
	TMOS_TimerInit( 0 );
	tmos_start_task( TMOS_ProcessEventRegister( on_event ), EVENT_LSI, MS1_TO_SYSTEM_TIME( LSI_PERIOD_MS ) );
	return 1;
}
