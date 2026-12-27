| Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
| start.S - program start, VBL hook through the VBR register, small 68030 tools
| CosmosEx Remote - remote screen, mouse and keyboard for the Atari (VNC compatible), TT030 engine
	.text
	.globl	_start
_start:
	move.l	4(%sp),%a5		| base page
	move.l	%a5,basepage
	move.l	12(%a5),%d0		| text
	add.l	20(%a5),%d0		| + data
	add.l	28(%a5),%d0		| + bss
	add.l	#256,%d0
	move.l	%d0,prgsize
	lea	mainstack_top,%sp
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

| ------------------------------------------------------------------ caches and VBR
	.globl	dcache_clear, caches_clear, get_vbr, set_vbr
dcache_clear:
	movec	%cacr,%d0
	or.w	#0x0800,%d0
	movec	%d0,%cacr
	rts
caches_clear:
	movec	%cacr,%d0
	or.w	#0x0808,%d0
	movec	%d0,%cacr
	rts
get_vbr:
	movec	%vbr,%d0
	rts
set_vbr:
	move.l	4(%sp),%d0
	movec	%d0,%vbr
	rts
| ------------------------------------------------------------------ screen interrupt
| The VBR table points here for vector 28. The routine found at $70 runs first
| (the one of TOS or of the current program), then our slice of work.
	.globl	vbl_entry, vbl_oldvec
vbl_entry:
	move.w	#0x0070,-(%sp)		| format 0 exception frame
	pea	vbl_after(%pc)
	move.w	%sr,-(%sp)
	move.l	%a0,-(%sp)
	move.l	vbl_oldvec,%a0		| address of location $70
	move.l	(%a0),-(%sp)		| current routine
	move.l	4(%sp),%a0
	move.l	(%sp),4(%sp)
	addq.l	#4,%sp
	rts
vbl_after:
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
	jsr	core_slice
	move.w	#0x2400,%sr
	move.l	saved_sp,%sp
	movem.l	(%sp)+,%d0-%d7/%a0-%a6
	clr.b	busy
9:	rte

| ------------------------------------------------------------------ fast comparison of a line
| int line_diff(const long *a, const long *b, int nlongs): index (>=0) of the first longword that differs, -1 if equal
| int line_diff2(...): same, but every other longword (steps of 8 bytes); nlongs = number of longwords read
	.globl	line_diff, line_diff2
line_diff:
	move.l	4(%sp),%a0
	move.l	8(%sp),%a1
	move.l	12(%sp),%d1
	moveq	#0,%d0
	move.l	%d1,-(%sp)
	and.w	#3,%d1
	bra.s	2f
1:	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	addq.l	#1,%d0
2:	dbra	%d1,1b
	move.l	(%sp),%d1
	lsr.l	#2,%d1
	bra.s	4f
3:	cmpm.l	(%a0)+,(%a1)+
	bne.s	8f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	7f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	6f
	cmpm.l	(%a0)+,(%a1)+
	bne.s	5f
	addq.l	#4,%d0
4:	dbra	%d1,3b
	addq.l	#4,%sp
	moveq	#-1,%d0
	rts
5:	addq.l	#1,%d0
6:	addq.l	#1,%d0
7:	addq.l	#1,%d0
8:	addq.l	#4,%sp
	rts
line_diff2:
	move.l	4(%sp),%a0
	move.l	8(%sp),%a1
	move.l	12(%sp),%d1
	move.l	%d2,-(%sp)
	moveq	#0,%d0
	move.l	%d1,-(%sp)
	and.w	#3,%d1
	bra.s	2f
1:	move.l	(%a0),%d2
	cmp.l	(%a1),%d2
	bne.s	8f
	addq.l	#8,%a0
	addq.l	#8,%a1
	addq.l	#1,%d0
2:	dbra	%d1,1b
	move.l	(%sp),%d1
	lsr.l	#2,%d1
	bra.s	4f
3:	move.l	(%a0),%d2
	cmp.l	(%a1),%d2
	bne.s	8f
	move.l	8(%a0),%d2
	cmp.l	8(%a1),%d2
	bne.s	7f
	move.l	16(%a0),%d2
	cmp.l	16(%a1),%d2
	bne.s	6f
	move.l	24(%a0),%d2
	cmp.l	24(%a1),%d2
	bne.s	5f
	lea	32(%a0),%a0
	lea	32(%a1),%a1
	addq.l	#4,%d0
4:	dbra	%d1,3b
	addq.l	#4,%sp
	move.l	(%sp)+,%d2
	moveq	#-1,%d0
	rts
5:	addq.l	#1,%d0
6:	addq.l	#1,%d0
7:	addq.l	#1,%d0
8:	addq.l	#4,%sp
	move.l	(%sp)+,%d2
	rts

	.globl	memcpy, memset
memcpy:
	move.l	4(%sp),%a1
	move.l	8(%sp),%a0
	move.l	12(%sp),%d0
	move.l	%d0,%d1
	lsr.l	#2,%d1
	bra.s	2f
1:	move.l	(%a0)+,(%a1)+
2:	subq.l	#1,%d1
	bpl.s	1b
	and.w	#3,%d0
	bra.s	4f
3:	move.b	(%a0)+,(%a1)+
4:	dbra	%d0,3b
	move.l	4(%sp),%d0
	move.l	%d0,%a0
	rts
memset:
	move.l	4(%sp),%a1
	move.l	8(%sp),%d1
	move.l	12(%sp),%d0
	bra.s	2f
1:	move.b	%d1,(%a1)+
2:	subq.l	#1,%d0
	bpl.s	1b
	move.l	4(%sp),%d0
	move.l	%d0,%a0
	rts

| ------------------------------------------------------------------ reboot, like Ctrl+Alt+Del
	.globl	warm_start
warm_start:
	move.w	#0x2700,%sr
	moveq	#0,%d0
	movec	%d0,%vbr
	movec	%d0,%cacr		| TOS turns the caches back on by itself
	move.l	4.w,%a0
	jmp	(%a0)

	.bss
	.even
	.globl	basepage, prgsize, busy
basepage:	.space	4
prgsize:	.space	4
vbl_oldvec:	.space	4
saved_sp:	.space	4
busy:		.space	2
	.space	8192
mainstack_top:	.space	4
	.space	16384
workstack_top:	.space	4
