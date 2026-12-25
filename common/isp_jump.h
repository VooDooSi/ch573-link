// Enter the USB ISP bootloader of the CH573 from the running program.
//
// ch32fun's jump_isprom() is a stub for the CH571/3. The bootloader (0x78000) starts by copying itself to RAM and
// then reads the BOOT pin (PB22). This does the same copy, patches the pin check to "pressed" and jumps to its main.
// The addresses are those DeqingSun found in the CH573 bootloader (SimpleUsbCdc.c in github.com/DeqingSun/arduino_core_ch32).
#pragma once

#include "ch32fun.h"
#include "fsusb.h"
#include "flash.h"

#define ISP_ROM           0x00078000
#define ISP_PIN_CHECK     0x00078154  // c.andi a0,1 at the end of the function that reads PB22

// The addresses below hold only for the bootloader version that has this instruction here.
static inline int isp_known( void )
{
	return *(const volatile uint16_t *)ISP_PIN_CHECK == 0x8905;
}

// The jump is made right after a reset: with Bluetooth running, the radio would still write to the RAM of the bootloader.
#define ISP_MAGIC         0xb0
static inline int isp_requested( void )
{
	int requested = R8_GLOB_RESET_KEEP == ISP_MAGIC && isp_known();
	R8_GLOB_RESET_KEEP = 0;
	return requested;
}

__attribute__((noreturn)) static void isp_request( void )
{
	USBFSReset(); // the host must see the detach
	Delay_Ms( 20 );
	R8_GLOB_RESET_KEEP = ISP_MAGIC;
	SYS_SAFE_ACCESS( R8_RST_WDOG_CTRL |= RB_SOFTWARE_RESET; );
	while( 1 );
}

// Runs from flash: it overwrites the RAM. Only registers and the top of the stack stay valid.
__attribute__((noinline, noreturn)) static void isp_jump( void )
{
	volatile uint32_t * dst = (volatile uint32_t *)0x20003800;
	const volatile uint32_t * src = (const volatile uint32_t *)(ISP_ROM + 0xa8);
	for( uint32_t i = 0; i < (0x1ec0 - 0xa8) / 4; i++ ) dst[i] = src[i];
	*(volatile uint16_t *)(0x20003800 + ISP_PIN_CHECK - ISP_ROM - 0xa8) = 0x4505; // li a0,1

	volatile uint32_t * bss = (volatile uint32_t *)0x20005618;
	for( uint32_t i = 0; i < 0x388 / 4; i++ ) bss[i] = 0;

	asm volatile(
		".option push\n"
		".option norelax\n"
		"li gp, 0x20005e10\n"
		"li t0, 0x20004948\n"
		"fence.i\n"
		"jr t0\n"
		".option pop\n" );
	__builtin_unreachable();
}

// For any other bootloader version: without a program in flash the chip starts the bootloader by itself.
// This firmware is gone afterwards. Runs from RAM and calls only RAM code: ch5xx_flash_cmd_erase() and
// ch5xx_flash_cmd_reset() return through __enable_irq(), which may be in the sector that was just erased.
__HIGH_CODE __attribute__((noreturn)) static void isp_erase_and_reset( void )
{
	ch5xx_flash_rom_open_erase_write(); // disables interrupts
	do
	{
		ch5xx_flash_rom_addr( 0x20, 0 ); // erase the 4K sector at 0
	} while( !ch5xx_flash_rom_wait() );

	// Reset the flash, then the chip (SYS_ResetExecute() of the WCH library).
	ch5xx_flash_rom_begin( 0x66 );
	ch5xx_flash_rom_end();
	ch5xx_flash_rom_begin( 0x99 );
	ch5xx_flash_rom_end();
	SYS_SAFE_ACCESS( R8_RST_WDOG_CTRL |= RB_SOFTWARE_RESET; );
	while( 1 );
}
