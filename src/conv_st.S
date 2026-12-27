| Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
| conv_st.S - reads and converts one tile (64x16 pixels of the canvas) on a 68000
	.text
| All functions follow the C calling convention: arguments on the stack, d0-d1/a0-a1 free, the others saved.
|
| ---- reading. The tile is copied from the screen to the shadow copy and to t, while two accumulators gather the OR
| and the AND of everything read: a plane whose OR is 0 or whose AND is FFFF does not vary within the tile.
| a0 = screen, a1 = shadow copy, a2 = t, a3 and a4 = bytes from the end of a tile line to the start of the next one
| d2, d3 = OR and AND of planes 0-1 (one plane per word), d4, d5 = the same for planes 2-3
|
| void tile_read_12(const void *screen, void *copy, void *t, int gap_screen, int gap_copy, int lines, int longs_per_line)
| void tile_read_4(... same, 4 planes, 8 lines)  Result: tile_or_and = OR of the 4 planes, AND of the 4 planes
	.globl	tile_read_12, tile_read_4, tile_or_and
tile_read_12:
	movem.l	%d2-%d7/%a2-%a4,-(%sp)
	movem.l	40(%sp),%a0-%a2
	move.l	52(%sp),%a3
	move.l	56(%sp),%a4
	move.l	60(%sp),%d6
	move.l	64(%sp),%d7
	moveq	#0,%d2			| OR starts from 0, AND from all ones
	moveq	#-1,%d3
	subq.w	#1,%d6
	cmp.w	#4,%d7
	beq.s	3f
1:	movem.l	(%a0)+,%d0-%d1		| 2 longwords: high resolution
	move.l	%d0,(%a1)+
	move.l	%d0,(%a2)+
	or.l	%d0,%d2
	and.l	%d0,%d3
	move.l	%d1,(%a1)+
	move.l	%d1,(%a2)+
	or.l	%d1,%d2
	and.l	%d1,%d3
	add.l	%a3,%a0
	add.l	%a4,%a1
	dbra	%d6,1b
	bra.s	4f
3:	movem.l	(%a0)+,%d0-%d1/%d4-%d5	| 4 longwords: medium resolution
	move.l	%d0,(%a1)+
	move.l	%d1,(%a1)+
	move.l	%d4,(%a1)+
	move.l	%d5,(%a1)+
	move.l	%d0,(%a2)+
	move.l	%d1,(%a2)+
	move.l	%d4,(%a2)+
	move.l	%d5,(%a2)+
	or.l	%d0,%d2
	and.l	%d0,%d3
	or.l	%d1,%d2
	and.l	%d1,%d3
	or.l	%d4,%d2
	and.l	%d4,%d3
	or.l	%d5,%d2
	and.l	%d5,%d3
	add.l	%a3,%a0
	add.l	%a4,%a1
	dbra	%d6,3b
4:	lea	tile_or_and,%a0		| planes 2 and 3 do not exist here: left as they are
	move.l	%d2,(%a0)
	move.l	%d3,8(%a0)
	movem.l	(%sp)+,%d2-%d7/%a2-%a4
	rts
tile_read_4:
	movem.l	%d2-%d7/%a2-%a5,-(%sp)
	movem.l	44(%sp),%a0-%a2
	move.l	56(%sp),%a3
	move.l	60(%sp),%a4
	move.w	#7,%a5			| line counter: no data register left
	moveq	#0,%d2
	moveq	#-1,%d3
	moveq	#0,%d4
	moveq	#-1,%d5
1:	movem.l	(%a0)+,%d0-%d1/%d6-%d7	| 2 groups of 16 pixels: d0, d6 = planes 0-1, d1, d7 = planes 2-3
	move.l	%d0,(%a1)+
	move.l	%d1,(%a1)+
	move.l	%d6,(%a1)+
	move.l	%d7,(%a1)+
	move.l	%d0,(%a2)+
	move.l	%d1,(%a2)+
	move.l	%d6,(%a2)+
	move.l	%d7,(%a2)+
	or.l	%d0,%d2
	and.l	%d0,%d3
	or.l	%d6,%d2
	and.l	%d6,%d3
	or.l	%d1,%d4
	and.l	%d1,%d5
	or.l	%d7,%d4
	and.l	%d7,%d5
	add.l	%a3,%a0
	add.l	%a4,%a1
	move.w	%a5,%d0
	subq.w	#1,%a5
	tst.w	%d0
	bne.s	1b
	lea	tile_or_and,%a0
	move.l	%d2,(%a0)+
	move.l	%d4,(%a0)+
	move.l	%d3,(%a0)+
	move.l	%d5,(%a0)
	movem.l	(%sp)+,%d2-%d7/%a2-%a5
	rts

| ---- int compare_planes(const u16 *t, int gap, int np, int n): compares n words of two planes. Returns 0 = equal
| everywhere, 1 = opposite everywhere, -1 = neither. The first word tells which of the two loops to run.
| a0 = first plane, a1 = second one (gap bytes further), d1 = np * 2 bytes from one word to the next, d4 = counter
	.globl	compare_planes
compare_planes:
	move.l	4(%sp),%a0
	move.l	8(%sp),%d0
	move.l	12(%sp),%d1
	movem.l	%d2-%d4,-(%sp)
	lea	0(%a0,%d0.w),%a1
	move.l	28(%sp),%d4
	subq.w	#1,%d4
	add.w	%d1,%d1
	move.w	(%a0),%d2
	move.w	(%a1),%d3
	eor.w	%d2,%d3			| 0 or FFFF expected everywhere
	beq.s	3f
	cmp.w	#-1,%d3
	bne.s	9f
2:	move.w	(%a0),%d2		| opposite
	not.w	%d2
	cmp.w	(%a1),%d2
	bne.s	9f
	add.w	%d1,%a0
	add.w	%d1,%a1
	dbra	%d4,2b
	moveq	#1,%d0
	bra.s	8f
3:	move.w	(%a0),%d2		| equal
	cmp.w	(%a1),%d2
	bne.s	9f
	add.w	%d1,%a0
	add.w	%d1,%a1
	dbra	%d4,3b
	moveq	#0,%d0
8:	movem.l	(%sp)+,%d2-%d4
	rts
9:	moveq	#-1,%d0
	bra.s	8b

| ---- conversions of a full tile: 8 screen lines, each written twice. void f(const void *plane0, const void *plane1,
| u8 *output). plane0 and plane1 point into t, where planes are still interleaved. The output is always even.
| "Doubled pixels": low resolution, each screen pixel is 2 pixels wide in the canvas. The tables are built by
| zrle_init: spread2 (byte -> 2 bits per pixel), double1, double2 and double4 (the same with doubled pixels).
|
	.globl	conv1_med, conv1_low, conv2_med, conv2_low, conv4_low
conv1_med:					| 1 plane out of 2: plain copy
	move.l	4(%sp),%a0
	move.l	12(%sp),%a1
	moveq	#7,%d1
1:	move.w	(%a0),(%a1)+
	move.w	4(%a0),(%a1)+
	move.w	8(%a0),(%a1)+
	move.w	12(%a0),(%a1)+
	move.l	-8(%a1),(%a1)+		| second copy of the line, read from the one just written
	move.l	-8(%a1),(%a1)+
	lea	16(%a0),%a0
	dbra	%d1,1b
	rts
conv1_low:					| 1 plane out of 4, doubled pixels
	move.l	4(%sp),%a0
	move.l	12(%sp),%a1
	move.l	%a2,-(%sp)
	lea	double1,%a2
	moveq	#7,%d1
1:	moveq	#0,%d0			| each byte: index into the table, 2 bytes out
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	move.w	0(%a2,%d0.w),(%a1)+
	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	move.w	0(%a2,%d0.w),(%a1)+
	addq.l	#6,%a0
	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	move.w	0(%a2,%d0.w),(%a1)+
	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	move.w	0(%a2,%d0.w),(%a1)+
	addq.l	#6,%a0
	move.l	-8(%a1),(%a1)+
	move.l	-8(%a1),(%a1)+
	dbra	%d1,1b
	move.l	(%sp)+,%a2
	rts
conv2_med:					| 2 planes, 4 groups per line
	move.l	4(%sp),%a0
	move.l	12(%sp),%a1
	movem.l	%d2-%d4/%a2,-(%sp)
	lea	spread2,%a2
	moveq	#7,%d3
1:	moveq	#3,%d4
2:	moveq	#0,%d0			| d2 = 16 pixels: plane 1 spread out and shifted left, OR plane 0 spread out
	moveq	#0,%d1
	move.b	2(%a0),%d0		| high byte of plane 1
	move.b	3(%a0),%d1
	add.w	%d0,%d0
	add.w	%d1,%d1
	move.w	0(%a2,%d0.w),%d2
	swap	%d2
	move.w	0(%a2,%d1.w),%d2
	add.l	%d2,%d2
	moveq	#0,%d0
	move.b	1(%a0),%d0		| low byte of plane 0
	add.w	%d0,%d0
	or.w	0(%a2,%d0.w),%d2
	swap	%d2
	moveq	#0,%d0
	move.b	(%a0),%d0
	add.w	%d0,%d0
	or.w	0(%a2,%d0.w),%d2
	swap	%d2
	move.l	%d2,(%a1)+
	addq.l	#4,%a0
	dbra	%d4,2b
	move.l	-16(%a1),(%a1)+
	move.l	-16(%a1),(%a1)+
	move.l	-16(%a1),(%a1)+
	move.l	-16(%a1),(%a1)+
	dbra	%d3,1b
	movem.l	(%sp)+,%d2-%d4/%a2
	rts
conv2_low:					| 2 planes out of 4, doubled pixels
	movem.l	%d2-%d4/%a2-%a3,-(%sp)
	move.l	24(%sp),%a0
	move.l	28(%sp),%a3
	move.l	32(%sp),%a1
	lea	double2,%a2
	moveq	#7,%d3
1:	moveq	#1,%d4
2:	moveq	#0,%d0			| 8 screen pixels = 1 longword: second plane shifted left, OR the first one
	move.b	(%a3)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	0(%a2,%d0.w),%d1
	add.l	%d1,%d1
	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	or.l	0(%a2,%d0.w),%d1
	move.l	%d1,(%a1)+
	moveq	#0,%d0
	move.b	(%a3)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	move.l	0(%a2,%d0.w),%d1
	add.l	%d1,%d1
	moveq	#0,%d0
	move.b	(%a0)+,%d0
	add.w	%d0,%d0
	add.w	%d0,%d0
	or.l	0(%a2,%d0.w),%d1
	move.l	%d1,(%a1)+
	addq.l	#6,%a0
	addq.l	#6,%a3
	dbra	%d4,2b
	move.l	-16(%a1),(%a1)+
	move.l	-16(%a1),(%a1)+
	move.l	-16(%a1),(%a1)+
	move.l	-16(%a1),(%a1)+
	dbra	%d3,1b
	movem.l	(%sp)+,%d2-%d4/%a2-%a3
	rts
| 4 planes, doubled pixels: for each plane byte, 8 pixels = 2 longwords (table double4, 256 x 8 bytes)
| d1-d4 collect the 16 pixels of a group, from plane 3 down to plane 0: shift left, then OR the next plane.
| PLANE o1,o2: adds the plane whose two bytes are at offsets o1 and o2
	.macro	PLANE o1,o2
	add.l	%d1,%d1
	add.l	%d2,%d2
	add.l	%d3,%d3
	add.l	%d4,%d4
	moveq	#0,%d0
	move.b	\o1(%a0),%d0
	lsl.w	#3,%d0
	or.l	0(%a2,%d0.w),%d1
	or.l	4(%a2,%d0.w),%d2
	moveq	#0,%d0
	move.b	\o2(%a0),%d0
	lsl.w	#3,%d0
	or.l	0(%a2,%d0.w),%d3
	or.l	4(%a2,%d0.w),%d4
	.endm
conv4_low:
	move.l	4(%sp),%a0
	move.l	12(%sp),%a1
	movem.l	%d2-%d6/%a2,-(%sp)
	lea	double4,%a2
	moveq	#7,%d5
1:	moveq	#1,%d6
2:	moveq	#0,%d0			| plane 3 comes first, no shift needed
	move.b	6(%a0),%d0
	lsl.w	#3,%d0
	move.l	0(%a2,%d0.w),%d1
	move.l	4(%a2,%d0.w),%d2
	moveq	#0,%d0
	move.b	7(%a0),%d0
	lsl.w	#3,%d0
	move.l	0(%a2,%d0.w),%d3
	move.l	4(%a2,%d0.w),%d4
	PLANE	4,5
	PLANE	2,3
	PLANE	0,1
	movem.l	%d1-%d4,(%a1)
	movem.l	%d1-%d4,32(%a1)		| the same, one line below
	lea	16(%a1),%a1
	addq.l	#8,%a0
	dbra	%d6,2b
	lea	32(%a1),%a1
	dbra	%d5,1b
	movem.l	(%sp)+,%d2-%d6/%a2
	rts
	.bss
	.even
tile_or_and:	.space	16			| OR of planes 0 to 3, then AND of planes 0 to 3 (8 words)
