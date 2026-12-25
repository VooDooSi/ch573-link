// Role, names and keys. A module keeps its own name and key (as programmer) and those of its programmers (as dongle) apart,
// so that a change of the role loses nothing.
#pragma once
#include <stdint.h>
#include "secure.h"

#define LINK_VERSION       "1.4"
#define NAME_MAX           16
#define PEERS              8

struct peer { char name[NAME_MAX + 1]; uint8_t key[KEY_LEN]; }; // unused when the name is empty

extern int settings_dongle; // the role: 1 = dongle, 0 = programmer. A change needs a restart

void settings_load( void );
const struct peer * settings_peer( void ); // the programmer itself, or the one the dongle uses; 0 = none

int settings_set_role( int dongle ); // from the next reset on. Returns 1 when it is stored
int settings_set_own( const struct peer * p ); // these return 1 when it is stored
int settings_add( const struct peer * p ); // to the dongle, which then works with it; 0 also when it is full or the name is bad

// minichlink -X over USB. Returns the length of the text in reply, or -1 when the command is not for the settings.
// *changed: the peer is another one now. *restart: the new role starts with a reset.
int settings_command( const char * command, int len, char * reply, const char * link_state, int * changed, int * restart );
