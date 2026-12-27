| Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
| p2c.S - converts interleaved planes to one byte per pixel, in 68000 instructions (shared by both engines)
| The loop over the planes is very short: it fits in the 256-byte instruction cache of the 68030.
| For each group of 16 pixels, planes are read from the last one to the first one:
| acc = acc*2 | N4tab[nibble] (4 bits -> 4 bytes worth 0 or 1).
	.text
	.even
N4tab:
	.long	0x00000000,0x00000001,0x00000100,0x00000101
	.long	0x00010000,0x00010001,0x00010100,0x00010101
	.long	0x01000000,0x01000001,0x01000100,0x01000101
	.long	0x01010000,0x01010001,0x01010100,0x01010101

| void hot_p2c_tile(const unsigned short *src, int planes, long stride_bytes, int nlines, unsigned long *dst)
| one group of 16 pixels over nlines lines (one Hextile tile) -> 16 bytes per line, one after the other
	.globl	hot_p2c_tile
hot_p2c_tile:
	movem.l	%d2-%d7/%a2-%a6,-(%sp)
	move.l	48(%sp),%a0
	move.l	52(%sp),%a4
	add.l	%a4,%a4
	move.l	56(%sp),%a6
	move.l	60(%sp),%d7
	move.l	64(%sp),%a1
	lea	N4tab(%pc),%a2
	subq.l	#1,%d7
	bmi	.Ltdone
.Ltline:
	moveq	#0,%d0
	moveq	#0,%d1
	moveq	#0,%d2
	moveq	#0,%d3
	move.l	%a0,%a5
	lea	0(%a0,%a4.l),%a3
.Ltplane:
	move.w	-(%a3),%d4
	add.l	%d0,%d0
	add.l	%d1,%d1
	add.l	%d2,%d2
	add.l	%d3,%d3
	move.w	%d4,%d5
	lsr.w	#8,%d5
	lsr.w	#2,%d5
	and.w	#0x3C,%d5
	or.l	0(%a2,%d5.w),%d0
	move.w	%d4,%d5
	lsr.w	#6,%d5
	and.w	#0x3C,%d5
	or.l	0(%a2,%d5.w),%d1
	move.w	%d4,%d5
	lsr.w	#2,%d5
	and.w	#0x3C,%d5
	or.l	0(%a2,%d5.w),%d2
	add.w	%d4,%d4
	add.w	%d4,%d4
	and.w	#0x3C,%d4
	or.l	0(%a2,%d4.w),%d3
	cmpa.l	%a5,%a3
	bne.s	.Ltplane
	move.l	%d0,(%a1)+
	move.l	%d1,(%a1)+
	move.l	%d2,(%a1)+
	move.l	%d3,(%a1)+
	add.l	%a6,%a0
	dbra	%d7,.Ltline
.Ltdone:
	movem.l	(%sp)+,%d2-%d7/%a2-%a6
	rts
