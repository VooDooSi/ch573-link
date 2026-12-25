// Link to the selected CH573 programmer over Bluetooth LE.
#pragma once
#include <stdint.h>

void link_init( void );
void link_poll( void );
void link_pair( int open ); // see pair.h; call it with every change

void link_open( void );  // look for the programmer and connect; goes on until link_close()
void link_close( void );
int link_ready( void );
int link_failed( void ); // it is not even looking
const char * link_state( void ); // in words

// One command at a time: link_send(), then link_reply() until it returns the answer.
void link_send( const uint8_t * data, int len );
uint8_t * link_reply( int * len );
