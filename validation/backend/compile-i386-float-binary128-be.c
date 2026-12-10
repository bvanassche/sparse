/*
 * Emit big-endian IEEE 754 binary128 static data (most significant quadword
 * first) with exact 128-bit integer conversion.
 */
long double ld_exact = ((unsigned __int128)1 << 100) + 1;
_Float128 q_round = ((unsigned __int128)1 << 127) +
		    ((unsigned __int128)1 << 14) + 1;

/*
 * check-name: compile-i386-float-binary128-be
 * check-command: compile --arch=sparc64 -Wno-decl $file | grep -v '[.]ident'
 *
 * check-output-start
	.file	"compile-i386-float-binary128-be.c"
.globl ld_exact
	.data
	.align 16
	.type	ld_exact, @object
	.size	ld_exact, 16
ld_exact:
	.quad	0x4063000000000000
	.quad	0x0000000000001000
.globl q_round
	.align 16
	.type	q_round, @object
	.size	q_round, 16
q_round:
	.quad	0x407e000000000000
	.quad	0x0000000000000001
 * check-output-end
 */
