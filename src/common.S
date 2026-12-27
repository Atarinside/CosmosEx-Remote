| Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
| common.S - small tools shared by both engines, in 68000 instructions
	.text
	.globl	ptermres
ptermres:				| ptermres(long size)
	move.l	4(%sp),%d0
	clr.w	-(%sp)
	move.l	%d0,-(%sp)
	move.w	#0x31,-(%sp)
	trap	#1

| long tos_call(int trap, const short *params, int nshorts): TOS call, trap 1 (GEMDOS), 13 (BIOS) or 14 (XBIOS)
	.globl	tos_call
tos_call:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%d3
	move.l	52(%sp),%a3
	move.l	56(%sp),%d4
	move.l	%sp,%a6
	move.l	%d4,%d0
	add.l	%d0,%d0
	add.l	%d0,%a3
	bra.s	2f
1:	move.w	-(%a3),-(%sp)
2:	dbra	%d4,1b
	cmp.w	#1,%d3
	beq.s	3f
	cmp.w	#13,%d3
	beq.s	4f
	trap	#14
	bra.s	5f
3:	trap	#1
	bra.s	5f
4:	trap	#13
5:	move.l	%a6,%sp
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

	.globl	linea_base
linea_base:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	.word	0xA000
	move.l	%a0,%d0
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts

	.globl	set_ipl
set_ipl:				| int set_ipl(int sr): returns the previous SR
	moveq	#0,%d0
	move.w	%sr,%d0
	move.l	4(%sp),%d1
	move.w	%d1,%sr
	rts

| mouse: hands a packet of the Atari keyboard over to the TOS routine
	.globl	call_mousevec
call_mousevec:				| call_mousevec(void *routine, unsigned char *packet)
	move.l	4(%sp),%a1
	move.l	8(%sp),%a0
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.w	%sr,-(%sp)
	or.w	#0x0600,%sr
	move.l	%a0,-(%sp)
	jsr	(%a1)
	addq.l	#4,%sp
	move.w	(%sp)+,%sr
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
