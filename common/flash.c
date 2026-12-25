#include "ch32fun.h"
#include <string.h>
#include "ch5xx_flash.h"
#include "flash.h"

// ch5xx_flash_cmd_erase() uses the page erase of newer chips.
__HIGH_CODE int flash_erase_sector( uint32_t addr )
{
	ch5xx_flash_rom_open_erase_write(); // disables interrupts
	ch5xx_flash_rom_addr( 0x20, addr );
	int ok = ch5xx_flash_rom_wait();
	ch5xx_flash_rom_close();
	return !ok;
}

int flash_write( uint32_t addr, const void * data, int len )
{
	if( ch5xx_flash_cmd_write( addr, (uint8_t *)data, len ) ) return -1;
	return memcmp( (const void *)addr, data, len );
}

void factory_id( char * out )
{
	__attribute__((aligned(4))) uint8_t mac[8];
	ch5xx_flash_cmd_get_rom_info( FACTORY_MAC, mac );
	for( int i = 0; i < 6; i++ ) out[i] = "0123456789abcdef"[mac[2 - i / 2] >> ( i & 1 ? 0 : 4 ) & 15];
}
