// The role of the USB dongle, chosen with minichlink -X role:dongle.
#pragma once

void dongle_main( void ) __attribute__((noreturn)); // after settings_load()
