// Flash of the CH573. The boot stub (stub/main.c) stays when new firmware comes over the air.
#pragma once
#include <stdint.h>

#define FLASH_SECTOR       4096
#define FLASH_APP          0x01000 // also in app.ld
#define FLASH_STAGING      0x38000 // a new application waits here
#define FLASH_APP_MAX      ( FLASH_STAGING - FLASH_APP )
#define FLASH_UPDATE       0x6e000 // struct update
#define FLASH_SETTINGS     0x6f000

// Written when the whole new application is in the staging area and checked, erased when it is copied.
struct update { uint32_t magic, len, not_len; };
#define UPDATE_MAGIC       0x55d0a7e1

int flash_erase_sector( uint32_t addr ); // these return 0 when they worked
int flash_write( uint32_t addr, const void * data, int len ); // both ends and data on a word

#define FACTORY_MAC        0x7f018 // for ch5xx_flash_cmd_get_rom_info(), lowest byte first
void factory_id( char * out ); // 6 hex digits, the end of the factory address

// From ch5xx_flash.h, which defines its functions and so can be included only once (flash.c).
void ch5xx_flash_rom_open_erase_write();
void ch5xx_flash_rom_addr( uint8_t cmd, uint32_t addr );
uint8_t ch5xx_flash_rom_wait();
void ch5xx_flash_rom_begin( uint8_t cmd );
void ch5xx_flash_rom_end();
void ch5xx_flash_cmd_get_rom_info( uint32_t addr, uint8_t * buf );
