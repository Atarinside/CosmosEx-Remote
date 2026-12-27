| Copyright (c) 2026 Atarinside.com - GPL v2 or later (see LICENSE)
| start.S - start code of random.c, in 68000 instructions: runs main in supervisor mode
	.text
	.globl	_start
_start:
	move.l	4(%sp),%a5		| base page: text + data + bss + 256 bytes are kept
	move.l	12(%a5),%d0
	add.l	20(%a5),%d0
	add.l	28(%a5),%d0
	add.l	#256,%d0
	lea	stack_top,%sp
	move.l	%d0,-(%sp)		| Mshrink
	move.l	%a5,-(%sp)
	clr.w	-(%sp)
	move.w	#0x4A,-(%sp)
	trap	#1
	lea	12(%sp),%sp
	pea	hide(%pc)		| Cconws: clear the screen, hide the text cursor
	move.w	#9,-(%sp)
	trap	#1
	addq.l	#6,%sp
	clr.l	-(%sp)			| Super(0)
	move.w	#0x20,-(%sp)
	trap	#1
	addq.l	#6,%sp
	move.l	%d0,-(%sp)
	jsr	main
	move.w	#0x20,-(%sp)		| Super(old stack), pushed above
	trap	#1
	addq.l	#6,%sp
	clr.w	-(%sp)			| Pterm0
	trap	#1
hide:	.ascii	"\033E\033f\0"
	.even
	.bss
	.even
	.space	4096
stack_top:	.space	4
