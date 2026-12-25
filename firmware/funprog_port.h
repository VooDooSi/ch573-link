#ifndef FUNPROG_PORT_H
#define FUNPROG_PORT_H

#include "ch32fun.h"

// Wiring. SWIO and SWCLK must be on port A.
#define PIN_SWD                  PA12 // SWIO / SWDIO: 10k pull-up to 3V3
#define PIN_SWC                  PA13 // SWCLK, only for 2-wire targets (X035, V20x ...)
#define PIN_LED                  PA8  // active low
#define PIN_SWD_MASK             (1 << (PIN_SWD & 0xf))
#define PIN_SWC_MASK             (1 << (PIN_SWC & 0xf))

#define FUN_PRINTF_DEBUG(format, args...)

#define STATUS_LED_ON            funDigitalWrite( PIN_LED, FUN_LOW )
#define STATUS_LED_OFF           funDigitalWrite( PIN_LED, FUN_HIGH )

// The target has its own supply.
#define POWER_SETUP
#define POWER_ON
#define POWER_OFF

#define DELAY_US(n)              Delay_Us(n)
#define DELAY_MS(n)              Delay_Ms(n)

// The bit timing needs code in RAM: flash has wait states.
#define IRAM                     __attribute__((section(".highcode")))

// The core cannot store words at odd addresses.
#define FUNPROG_BUFFER_NEED_ALIGN 1

static void VendorCommand( const char * buffer, unsigned short len );
static void ExitProgrammer( void ) { }

#endif
