// New firmware through the funprog commands, see minichlink -X ota:FILE.
#pragma once
#include <stdint.h>
#include "settings.h"

// 0xfe, then OTA_BEGIN + 0: length (4), SHA-256 (32); + 1: offset (4), count (1), data; + 2: check it and start it.
// The programmer and the dongle have their own codes: the dongle passes those of the programmer on.
#define OTA_BEGIN          ( settings_dongle ? 0xf4 : 0xf0 )

// Returns 1 and the status (0 = good) when it was a command for this; *restart: reset the chip after the reply.
int ota_command( const uint8_t * command, int len, uint8_t * status, int * restart );
