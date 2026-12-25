// Runs in the RAM of a CH32V003 or V00x and writes flash pages, see write_block.h. After it follow a flag and the data of one page.
// The debugger halts the core, puts a page and the flag there and lets it go on. DMDATA1 then shows a sum over the data in the RAM
// (sum = sum * 33 + word) and, when the page is written, the complement of the same sum over the flash.
// Set by the debugger: ra = first page, gp = page size, tp = data. Those of WriteWord(): a1 = DMDATA1, a2 = FLASH->STATR,
// a3 = PAGE_PG | BUF_LOAD. s0, s1 and a0 are its own too. No other registers: these chips have 16.
// A page is loaded whole and started once: started for every 64 bytes, some bits came out wrong. An empty page is erased too:
// written again and again without that, single bits of it become 0.
.section .rodata
.balign 4
.global target_write
.global target_write_end

.macro wait_flash
1:	lw a4, 0(a2)
	andi a4, a4, 1
	bnez a4, 1b
.endm
// t2 = sum over the page at \from; uses \from, t0, a4, a5
.macro sum from
	add a5, \from, gp
	li t2, 0
1:	lw a4, 0(\from)
	slli t0, t2, 5
	add t2, t2, t0
	add t2, t2, a4
	addi \from, \from, 4
	bne \from, a5, 1b
.endm
.macro ctlr value
	li a4, \value
	sw a4, 4(a2)
.endm

target_write:
	sw gp, 0(a1) // it runs
page:
	lw t0, -4(tp)
	beqz t0, page
	sw zero, -4(tp)
	mv t1, tp
	sum t1
	sw t2, 0(a1)
	ctlr 0x20000 // PAGE_ER
	sw ra, 8(a2)
	ctlr 0x20040 // PAGE_ER, STRT
	wait_flash
	ctlr 0x10000 // PAGE_PG
	ctlr 0x90000 // PAGE_PG, BUF_RST
	sw ra, 8(a2)
	wait_flash
	mv t0, tp
	mv t1, ra
	add a5, ra, gp
2:	lw a4, 0(t0)
	sw a4, 0(t1)
	sw a3, 4(a2)
	wait_flash
	addi t0, t0, 4
	addi t1, t1, 4
	bne t1, a5, 2b
	ctlr 0x10040 // PAGE_PG, STRT
	wait_flash
	sw zero, 4(a2)
	lw a4, 0(a2)
	lw a4, -4(a5) // the first read after programming gives a CH32V003 an old word
	sum ra
	not t2, t2
	sw t2, 0(a1)
	j page
.balign 4
target_write_end:
