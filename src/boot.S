| Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
| boot.S - first code executed: recognises the machine and hands over to the matching engine.
| Plain 68000 code, runs everywhere. Each engine (TT = 68030, ST = 68000) is a complete program, linked separately.
	.text
	.globl	_start
_start:
	clr.l	-(%sp)			| Super(0)
	move.w	#0x20,-(%sp)
	trap	#1
	addq.l	#6,%sp
	move.l	%d0,%d6
	moveq	#0,%d3			| _MCH: 0 = ST (or an old TOS without a cookie jar)
	moveq	#0,%d4			| _CPU
	move.l	0x5A0.w,%d0
	beq.s	3f
	move.l	%d0,%a0
1:	move.l	(%a0)+,%d1
	move.l	(%a0)+,%d2
	tst.l	%d1
	beq.s	3f
	cmp.l	#0x5F4D4348,%d1
	bne.s	2f
	move.l	%d2,%d3
2:	cmp.l	#0x5F435055,%d1
	bne.s	1b
	move.l	%d2,%d4
	bra.s	1b
3:	move.l	%d6,-(%sp)		| back to user mode
	move.w	#0x20,-(%sp)
	trap	#1
	addq.l	#6,%sp
	swap	%d3
	cmp.w	#2,%d3			| TT
	bne.s	4f
	cmp.l	#30,%d4
	bne.s	refused
	jmp	t__start
4:	cmp.w	#1,%d3			| 0 = ST, 1 = STE and Mega STE, 3 = Falcon
	bhi.s	refused
	tst.l	%d4			| accelerator board: not supported
	bne.s	refused
	jmp	s__start
refused:	pea	msg(%pc)
	move.w	#9,-(%sp)
	trap	#1
	addq.l	#6,%sp
	clr.w	-(%sp)
	trap	#1
msg:	.ascii	"\r\nCosmosEx Remote : machine non g\202r\202e (ST, STE, Mega STE ou TT030). Rien d'install\202.\r\nUnsupported machine (ST, STE, Mega STE or TT030 needed). Nothing installed.\r\n\0"
	.even
