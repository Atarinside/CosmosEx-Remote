| Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
| start_st.S - 68000 engine: start, VBL and 200 Hz timer hooks (XBRA), small tools
| The 68000 has no VBR register. We hook $70 (VBL) and $114 (timer): if a program replaces one of them without
| calling the previous routine, the other hook puts it back on top (and calls the routine of the program first).
| The picture only freezes if a program takes or disables both.
	.text
	.globl	_start
_start:
	move.l	4(%sp),%a5		| base page
	move.l	%a5,basepage
	move.l	12(%a5),%d0		| text
	add.l	20(%a5),%d0		| + data
	add.l	28(%a5),%d0		| + bss
	add.l	#256,%d0
	lea	all_end,%sp		| stack of the installation: at the very top, in the part given back to TOS at the end
	move.l	%d0,-(%sp)		| Mshrink
	move.l	%a5,-(%sp)
	clr.w	-(%sp)
	move.w	#0x4A,-(%sp)
	trap	#1
	lea	12(%sp),%sp
	jsr	main
	move.w	%d0,-(%sp)		| Pterm
	move.w	#0x4C,-(%sp)
	trap	#1

	.globl	dcache_clear
dcache_clear:				| no cache on a 68000
	rts
| ------------------------------------------------------------------ screen interrupt
| Reached from a hook (table built by main_st.c): address of the next routine pushed, then SR and PC.
	.globl	vbl_common, hz_common
vbl_common:
	st	vbl_seen
	tst.b	inside			| called again down the chain, from the routine of a program: pass it on
	bne.s	1f
	st	inside
	clr.w	inside_age
	subq.l	#6,%sp			| the next routine will end with RTE and come back to vbl_after
	move.l	6(%sp),(%sp)
	move.w	%sr,4(%sp)
	move.l	#vbl_after,6(%sp)
1:	rts
vbl_after:
	clr.b	inside
	tst.b	busy
	bne.s	9f
	st	busy
	movem.l	%d0-%d7/%a0-%a6,-(%sp)
	move.l	%sp,saved_sp
	move.w	60(%sp),%d0		| SR of the interrupted program
	and.w	#0x0700,%d0
	cmp.w	#0x0300,%d0
	bls.s	1f
	move.w	#0x0300,%d0
1:	or.w	#0x2000,%d0
	lea	workstack_top,%sp
	move.w	%d0,%sr
	jsr	guard_hz
	jsr	core_slice
	move.w	#0x2400,%sr
	move.l	saved_sp,%sp
	movem.l	(%sp)+,%d0-%d7/%a0-%a6
	clr.b	busy
9:	rte
| 200 Hz timer: watches the VBL hook, then goes on to the next routine
hz_common:
	st	hz_seen
	addq.w	#1,vbl_abs		| ticks since the VBL last came through us
	tst.b	vbl_seen
	beq.s	1f
	clr.b	vbl_seen
	clr.w	vbl_abs
1:	tst.b	inside
	beq.s	2f
	addq.w	#1,inside_age		| a VBL routine that never returns: forget that we are inside
	cmp.w	#12,inside_age
	bcs.s	2f
	clr.b	inside
2:	cmp.w	#12,vbl_abs
	bcs.s	3f
	clr.w	vbl_abs
	movem.l	%d0-%d1/%a0-%a1,-(%sp)
	jsr	guard_vbl
	movem.l	(%sp)+,%d0-%d1/%a0-%a1
3:	rts

| int line_diff(const long *a, const long *b, int nlongs): index (>=0) of the first longword that differs, -1 if equal
	.globl	line_diff
line_diff:
	move.l	4(%sp),%a0
	move.l	8(%sp),%a1
	move.l	12(%sp),%d1
	moveq	#0,%d0
	move.w	%d1,-(%sp)
	and.w	#7,%d1
	bra.s	2f
1:	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
2:	dbra	%d1,1b
	move.w	(%sp),%d1
	lsr.w	#3,%d1
	bra.s	4f
3:	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
4:	dbra	%d1,3b
	addq.l	#2,%sp
	moveq	#-1,%d0
	rts
8:	move.l	%a0,%d0
	sub.l	6(%sp),%d0		| 2 bytes pushed: 4(%sp) became 6(%sp)
	lsr.l	#2,%d0
	subq.l	#1,%d0
	addq.l	#2,%sp
	rts

	.globl	memcpy, memset
memcpy:					| odd addresses accepted (byte by byte)
	move.l	4(%sp),%a1
	move.l	8(%sp),%a0
	move.l	12(%sp),%d0
	move.w	%a0,%d1
	btst	#0,%d1
	bne.s	5f
	move.w	%a1,%d1
	btst	#0,%d1
	bne.s	5f
	move.l	%d0,%d1
	lsr.l	#2,%d1
	bra.s	2f
1:	move.l	(%a0)+,(%a1)+
2:	dbra	%d1,1b			| less than 256 KB
	and.w	#3,%d0
	bra.s	4f
3:	move.b	(%a0)+,(%a1)+
4:	dbra	%d0,3b
	move.l	4(%sp),%d0
	move.l	%d0,%a0
	rts
5:	bra.s	4b			| less than 64 KB
memset:
	move.l	4(%sp),%a1
	move.b	11(%sp),%d1
	move.l	12(%sp),%d0
	add.l	%d0,%a1
	move.l	%d2,-(%sp)
	move.b	%d1,-(%sp)		| byte -> longword
	move.w	(%sp)+,%d2
	move.b	%d1,%d2
	move.w	%d2,%d1
	swap	%d1
	move.w	%d2,%d1
	move.w	%a1,%d2
	btst	#0,%d2
	beq.s	1f
	subq.l	#1,%d0
	bmi.s	9f
	move.b	%d1,-(%a1)
1:	move.l	%d0,%d2			| from the end, 4 bytes at a time
	lsr.l	#2,%d2
	bra.s	3f
2:	move.l	%d1,-(%a1)
3:	dbra	%d2,2b
	and.w	#3,%d0
	bra.s	5f
4:	move.b	%d1,-(%a1)
5:	dbra	%d0,4b
9:	move.l	(%sp)+,%d2
	move.l	4(%sp),%d0
	move.l	%d0,%a0
	rts

| ------------------------------------------------------------------ 32-bit arithmetic
| (the libgcc of the compiler is built for the 68020)
	.globl	__mulsi3, __udivsi3, __umodsi3, __divsi3, __modsi3, __clzsi2
__mulsi3:
	move.w	4(%sp),%d0
	mulu.w	10(%sp),%d0
	move.w	6(%sp),%d1
	mulu.w	8(%sp),%d1
	add.w	%d1,%d0
	swap	%d0
	clr.w	%d0
	move.w	6(%sp),%d1
	mulu.w	10(%sp),%d1
	add.l	%d1,%d0
	rts
| d0 / d1 -> quotient d0, remainder d1
udiv:	cmp.l	#0x10000,%d1
	bcc.s	3f
	move.l	%d2,-(%sp)
	move.l	%d0,%d2
	clr.w	%d2
	swap	%d2
	divu.w	%d1,%d2
	move.l	%d3,-(%sp)
	move.w	%d2,%d3			| high quotient
	swap	%d3
	move.w	%d0,%d2			| remainder:low
	divu.w	%d1,%d2
	move.w	%d2,%d3
	move.l	%d3,%d0
	clr.w	%d2
	swap	%d2
	move.l	%d2,%d1
	move.l	(%sp)+,%d3
	move.l	(%sp)+,%d2
	rts
3:	movem.l	%d2-%d4,-(%sp)		| large divisor: 16 rounds
	move.l	%d1,%d2
	move.l	%d0,%d1
	clr.w	%d1
	swap	%d1			| remainder
	swap	%d0
	clr.w	%d0			| low bits still to shift in
	moveq	#15,%d3
	moveq	#0,%d4
4:	add.l	%d0,%d0
	addx.l	%d1,%d1
	add.w	%d4,%d4
	cmp.l	%d2,%d1
	bcs.s	5f
	sub.l	%d2,%d1
	addq.w	#1,%d4
5:	dbra	%d3,4b
	move.l	%d4,%d0
	movem.l	(%sp)+,%d2-%d4
	rts
__udivsi3:
	move.l	4(%sp),%d0
	move.l	8(%sp),%d1
	bra.s	udiv
__umodsi3:
	move.l	4(%sp),%d0
	move.l	8(%sp),%d1
	bsr.s	udiv
	move.l	%d1,%d0
	rts
__divsi3:
	move.l	4(%sp),%d0
	bpl.s	1f
	neg.l	%d0
1:	move.l	8(%sp),%d1
	bpl.s	2f
	neg.l	%d1
2:	bsr	udiv
	move.w	4(%sp),%d1
	move.w	8(%sp),%a0
	exg	%d2,%a0
	eor.w	%d2,%d1
	exg	%d2,%a0
	bpl.s	3f
	neg.l	%d0
3:	rts
__modsi3:
	move.l	4(%sp),%d0
	bpl.s	1f
	neg.l	%d0
1:	move.l	8(%sp),%d1
	bpl.s	2f
	neg.l	%d1
2:	bsr	udiv
	move.l	%d1,%d0
	tst.w	4(%sp)
	bpl.s	3f
	neg.l	%d0
3:	rts
__clzsi2:
	move.l	4(%sp),%d1
	moveq	#0,%d0
	cmp.l	#0x10000,%d1
	bcc.s	1f
	moveq	#16,%d0
	swap	%d1
1:	tst.l	%d1
	bmi.s	3f
2:	addq.l	#1,%d0
	add.l	%d1,%d1
	bpl.s	2b
3:	rts

| ------------------------------------------------------------------ reboot, like Ctrl+Alt+Del
	.globl	warm_start
warm_start:
	move.w	#0x2700,%sr
	move.l	4.w,%a0
	jmp	(%a0)

	.bss
	.even
	.globl	basepage, busy, vbl_seen, hz_seen, inside
basepage:	.space	4
saved_sp:	.space	4
busy:		.space	1
vbl_seen:		.space	1
hz_seen:		.space	1
inside:		.space	1
inside_age:	.space	2
vbl_abs:	.space	2
	.space	6144
workstack_top:	.space	4
