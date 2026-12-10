/*
 * Emit big-endian IEEE 754 binary128 static data (most significant quadword
 * first) with preserved NaN sign and exact 128-bit integer conversion.
 */
long double ld_exact = ((unsigned __int128)1 << 100) + 1;
long double ld_nan_a = 1e5000L - 1e5000L;
long double ld_nan_b = -(1e5000L - 1e5000L);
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
.globl ld_nan_a
	.align 16
	.type	ld_nan_a, @object
	.size	ld_nan_a, 16
ld_nan_a:
	.quad	0x7fff800000000000
	.quad	0x0000000000000000
.globl ld_nan_b
	.align 16
	.type	ld_nan_b, @object
	.size	ld_nan_b, 16
ld_nan_b:
	.quad	0xffff800000000000
	.quad	0x0000000000000000
.globl q_round
	.align 16
	.type	q_round, @object
	.size	q_round, 16
q_round:
	.quad	0x407e000000000000
	.quad	0x0000000000000001
 * check-output-end
 */
