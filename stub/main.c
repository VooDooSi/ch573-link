// Boot stub in the first flash sector: puts a new application in place, then starts the application. The update mark is
// erased last, so a power failure in the middle only means that the copy starts again.

#include "ch32fun.h"
#include <string.h>
#include "flash.h"

static int copy( uint32_t len )
{
	__attribute__((aligned(4))) static uint8_t page[256];
	for( uint32_t i = 0; i < len; i += sizeof(page) )
	{
		if( i % FLASH_SECTOR == 0 )
		{
			if( !memcmp( (const void *)( FLASH_APP + i ), (const void *)( FLASH_STAGING + i ), FLASH_SECTOR ) )
			{
				i += FLASH_SECTOR - sizeof(page); // the same already, also after a power failure
				continue;
			}
			if( flash_erase_sector( FLASH_APP + i ) ) return -1;
		}
		memcpy( page, (const void *)( FLASH_STAGING + i ), sizeof(page) );
		if( flash_write( FLASH_APP + i, page, sizeof(page) ) ) return -1;
	}
	return 0;
}

int main()
{
	const volatile struct update * u = (const volatile struct update *)FLASH_UPDATE;
	if( u->magic == UPDATE_MAGIC && u->len == ~u->not_len && u->len <= FLASH_APP_MAX )
	{
		SystemInit(); // full speed
		while( copy( u->len ) ); // half an application must not start
		flash_erase_sector( FLASH_UPDATE );
	}
	( (void (*)( void ))FLASH_APP )();
	while( 1 );
}
