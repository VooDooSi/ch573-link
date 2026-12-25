// Flash of a CH32V003 and V00x, in the place of WriteBlock() of ch32fun, which is slow (18 ms for 64 bytes) and starts the
// programming after every 64 bytes. The pages of a V00x have 256 bytes, so their first bytes were programmed four times and single
// bits came out as 0.
//
// From the second page on, when nothing else came in between, a program in the RAM of the target writes (target_write.S). The first
// one goes step by step and leaves the RAM alone: a debugger writes single pages for its breakpoints. minichlink always writes whole
// pages, block after block.
//
// On the wire of the target about one word in a million arrives with a wrong bit. Every page is therefore checked: here against the sums
// that the target makes over its RAM and its flash, a page that goes step by step by reading it back.
//
// The answer for the last block of a page comes when its data are right in the RAM; the target writes while the next block is on its
// way here. A page that did not get into the flash is written again from the RAM. If that does not help either, the next block fails.
// shortcut: after the very last page nobody asks any more, so an error there is not reported. Read back where that matters.

#define TARGET_RAM         0x20000000
#define CSR_DCSR           0x07b0
#define CSR_DPC            0x07b1
#define REG_RA             0x1001
#define REG_GP             0x1003
#define REG_TP             0x1004
#define PAGE_MS            40 // erase, write and read back take about 6

extern const uint32_t target_write[], target_write_end[];
#define TARGET_FLAG        ( TARGET_RAM + ( target_write_end - target_write ) * 4 )

static uint32_t next_block; // 0: the next block starts something new
static enum { SLOW, FAST, NOT_FAST } writer; // NOT_FAST: the program does not run on this target
static uint32_t old_pc, page_sum;
static uint32_t page_data[64]; // the page that comes in now, to send it to the target again
static uint32_t started; // address of the page that the target writes now, 0: none
static uint32_t failed; // address of the block that was refused because the page before it failed

static int target_reg( struct SWIOState * iss, int reg, uint32_t * value )
{
	MCFWriteReg32( iss, DMCOMMAND, 0x00220000 | reg );
	if( WaitForDoneOp( iss ) ) return -1;
	return MCFReadReg32( iss, BDMDATA0, value );
}

static int target_set_reg( struct SWIOState * iss, int reg, uint32_t value )
{
	MCFWriteReg32( iss, BDMDATA0, value );
	MCFWriteReg32( iss, DMCOMMAND, 0x00230000 | reg );
	return WaitForDoneOp( iss );
}

static int target_halt( struct SWIOState * iss )
{
	uint32_t status = 0;
	for( int i = 0; i < 100; i++ )
	{
		MCFWriteReg32( iss, DMCONTROL, 0x80000001 );
		if( MCFReadReg32( iss, DMSTATUS, &status ) == 0 && ( status & 1 << 9 ) && status != 0xffffffff ) break;
	}
	MCFWriteReg32( iss, DMCONTROL, 0x00000001 );
	return status & 1 << 9 ? 0 : -1;
}

static int target_start( struct SWIOState * iss )
{
	MCFWriteReg32( iss, DMABSTRACTAUTO, 0 );
	iss->statetag = STTAG( "RDSQ" ); // WriteWord() has to set up its command again, but not its registers
	if( target_set_reg( iss, CSR_DPC, TARGET_RAM ) ) return -1; // every WriteWord() changes it
	MCFWriteReg32( iss, DMCONTROL, 0x40000001 );
	return 0;
}

// Until DMDATA1 has one of these values
static int target_wait( struct SWIOState * iss, uint32_t a, uint32_t b, int ms )
{
	uint32_t value, start = funSysTick32(); // counts down
	do if( MCFReadReg32( iss, BDMDATA1, &value ) == 0 && ( value == a || value == b ) ) return 0;
	while( start - funSysTick32() < ms * DELAY_MS_TIME );
	return -1;
}

static int target_load( struct SWIOState * iss, uint32_t page )
{
	uint32_t to = TARGET_RAM, dcsr;
	WaitForDoneOp( iss ); // clears an old error
	iss->statetag = STTAG( "XXXX" );
	for( const uint32_t * p = target_write; p < target_write_end; p++, to += 4 ) WriteWord( iss, to, *p );
	WriteWord( iss, to, 0 );
	if( WaitForDoneOp( iss ) ) return -1;
	MCFWriteReg32( iss, DMABSTRACTAUTO, 0 );
	if( target_reg( iss, CSR_DCSR, &dcsr ) || target_set_reg( iss, CSR_DCSR, dcsr & ~4 ) || // no single step
	    target_set_reg( iss, 0x0300, 0 ) || // mstatus: no interrupts
	    target_set_reg( iss, REG_RA, page ) || target_set_reg( iss, REG_GP, iss->sectorsize ) ||
	    target_set_reg( iss, REG_TP, TARGET_FLAG + 4 ) ) return -1;
	// A CH32V006 ignores the first start of a session.
	int error = 1;
	for( int i = 0; i < 5 && error; i++ )
		error = target_start( iss ) || target_wait( iss, iss->sectorsize, iss->sectorsize, 2 ) | target_halt( iss );
	return error;
}

// The page that the target writes is in the flash, and the target is halted.
static int write_finish( struct SWIOState * iss )
{
	const uint32_t page = started;
	started = 0;
	if( !page ) return 0;
	for( int i = 0; i < 3; i++ )
	{
		if( i && ( target_load( iss, page ) || ( WriteWord( iss, TARGET_FLAG, 1 ), target_start( iss ) ) ) ) continue;
		int error = target_wait( iss, ~page_sum, ~page_sum, PAGE_MS );
		if( target_halt( iss ) == 0 && !error ) return 0;
	}
	return -18;
}

static void write_end( struct SWIOState * iss )
{
	write_finish( iss );
	next_block = failed = 0;
	if( writer == FAST )
	{
		MCFWriteReg32( iss, DMABSTRACTAUTO, 0 );
		target_set_reg( iss, CSR_DPC, old_pc );
		iss->statetag = STTAG( "XXXX" );
	}
	writer = SLOW;
}

static int write_fast( struct SWIOState * iss, uint32_t address )
{
	const uint32_t offset = address & ( iss->sectorsize - 1 );
	if( write_finish( iss ) )
	{
		failed = address;
		return -18;
	}
	for( int try = 0; try < 4; try++ )
	{
		uint32_t i = offset;
		if( try )
		{
			Delay_Ms( 10 ); // the target went on and wrote the wrong data
			if( target_halt( iss ) || target_load( iss, address - offset ) ) continue;
			i = 0;
		}
		if( !i ) page_sum = 0;
		for( ; i < offset + 64; i += 4 )
		{
			WriteWord( iss, TARGET_FLAG + 4 + i, page_data[i / 4] );
			page_sum = page_sum * 33 + page_data[i / 4];
		}
		if( offset + 64 < iss->sectorsize ) return 0;
		WriteWord( iss, TARGET_FLAG, 1 );
		if( target_start( iss ) || target_wait( iss, page_sum, ~page_sum, 5 ) ) continue;
		started = address - offset;
		return 0;
	}
	target_halt( iss );
	return -19;
}

static int write_v00x( struct SWIOState * iss, uint32_t address, const uint8_t * data, int erase )
{
	const uint32_t ctlr = 0x40022010, offset = address & 255;
	int error;
	if( !iss->flash_unlocked && ( error = UnlockFlash( iss ) ) ) return error;
	if( !offset )
	{
		if( erase && ( error = EraseFlash( iss, address, 64, 0 ) ) ) return error;
		WriteWord( iss, ctlr, CR_PAGE_PG );
		WriteWord( iss, ctlr, CR_PAGE_PG | CR_BUF_RST );
		if( WaitForFlash( iss ) ) return -11;
	}
	for( int i = 0; i < 64; i += 4 )
	{
		uint32_t word;
		memcpy( &word, data + i, 4 );
		if( WriteWord( iss, address + i, word ) ) return -12;
	}
	if( offset < 256 - 64 ) return 0;
	WriteWord( iss, 0x40022014, address - offset ); // FLASH->ADDR
	WriteWord( iss, ctlr, CR_PAGE_PG | CR_STRT_Set );
	if( WaitForFlash( iss ) ) return -16;
	WriteWord( iss, ctlr, 0 );
	return 0;
}

static int page_wrong( struct SWIOState * iss, uint32_t page )
{
	uint32_t word;
	ReadWord( iss, page + iss->sectorsize - 4, &word ); // the first read after programming gives a CH32V003 an old word
	for( int i = 0; i < iss->sectorsize; i += 4 ) if( ReadWord( iss, page + i, &word ) || word != page_data[i / 4] ) return 1;
	return 0;
}

// Step by step, block after block. page_data holds the page up to here.
static int write_slow( struct SWIOState * iss, uint32_t address, int erase )
{
	const uint32_t offset = address & ( iss->sectorsize - 1 ), page = address - offset;
	uint32_t at = offset;
	int error = 0;
	for( int try = 0; try < 4; try++ )
	{
		for( error = 0; !error && at < offset + 64; at += 64 )
		{
			uint8_t * data = (uint8_t *)page_data + at;
			error = iss->target_chip_type == CHIP_CH32V00x ? write_v00x( iss, page + at, data, erase ) : WriteBlock( iss, page + at, data, 64, erase );
		}
		if( !error && ( offset + 64 < iss->sectorsize || !page_wrong( iss, page ) ) ) return 0;
		WaitForDoneOp( iss ); // clears an error
		iss->statetag = STTAG( "XXXX" );
		at = 0;
		erase = 1;
	}
	return error ? error : -18;
}

static int write_block( struct SWIOState * iss, uint32_t address, uint8_t * data, uint8_t len, uint8_t erase )
{
	const int follows = next_block && address == next_block;
	int error;
	if( DetermineChipTypeAndSectorInfo( iss, NULL ) ) return -9;
	const int v00x = iss->target_chip_type == CHIP_CH32V00x && iss->sectorsize == 256, flash = address >> 24 == 0x08;
	if( ( iss->target_chip_type != CHIP_CH32V003 && !v00x ) || len != 64 || ( address & 63 ) ||
	    !( flash || ( v00x && address >> 16 == 0x1fff && address >> 8 != 0x1ffff8 ) ) ) // the last: option bytes
	{
		write_end( iss );
		return WriteBlock( iss, address, data, len, erase );
	}
	if( failed && address == failed ) return -18; // minichlink tries it again
	if( !follows )
	{
		write_end( iss );
		if( address & ( iss->sectorsize - 1 ) ) return -17; // the start of the page is missing
	}
	else if( writer == SLOW && flash && erase && !( address & ( iss->sectorsize - 1 ) ) )
	{
		WaitForDoneOp( iss );
		MCFWriteReg32( iss, DMABSTRACTAUTO, 0 );
		error = target_reg( iss, CSR_DPC, &old_pc );
		writer = error || target_load( iss, address ) ? NOT_FAST : FAST;
		if( writer == NOT_FAST )
		{
			target_halt( iss );
			if( !error ) target_set_reg( iss, CSR_DPC, old_pc );
			iss->statetag = STTAG( "XXXX" );
		}
	}
	memcpy( (uint8_t *)page_data + ( address & ( iss->sectorsize - 1 ) ), data, 64 );
	error = writer == FAST ? write_fast( iss, address ) : write_slow( iss, address, erase );
	next_block = error ? 0 : address + 64;
	return error;
}

// Reads a block again when a word had a wrong parity or a status said, right or wrong, that something failed.
static int read_blob( struct SWIOState * iss, uint32_t address, uint32_t len, uint8_t * data )
{
	int result;
	for( int try = 0; try < 4; try++ )
	{
		swio_bad = 0;
		result = ReadBinaryBlob( iss, address, len, data );
		if( !swio_bad && !result ) break;
		WaitForDoneOp( iss ); // clears an error
		iss->statetag = STTAG( "XXXX" );
	}
	return result;
}

// From the main loop: the last page of all
static void write_poll( struct SWIOState * iss )
{
	static uint32_t page, since;
	if( started != page )
	{
		page = started;
		since = millis();
	}
	else if( page && millis() - since > 100 ) write_finish( iss );
}
