/*
 * Emit the 128-bit long double static data of arm64 in the IEEE 754
 * binary128 format, least significant quadword first, including signed
 * NaNs and exact/rounded 128-bit integer casts.
 */
long double l1 = 1.5L;
long double l2 = -0x1.123456789abcdp+1000L;
long double l3 = 1e5000L - 1e5000L;
long double l4 = -(1e5000L - 1e5000L);
long double l5 = ((unsigned __int128)1 << 100) + 1;
long double l6 = ((unsigned __int128)1 << 127) + ((unsigned __int128)1 << 14) + 1;

/*
 * check-name: compile-i386-ldouble-binary128
 * check-command: compile --arch=arm64 -Wno-decl $file | grep -v '[.]ident'
 *
 * check-output-start
	.file	"compile-i386-ldouble-binary128.c"
.globl l1
	.data
	.align 16
	.type	l1, @object
	.size	l1, 16
l1:
	.quad	0x0000000000000000
	.quad	0x3fff800000000000
.globl l2
	.align 16
	.type	l2, @object
	.size	l2, 16
l2:
	.quad	0xd000000000000000
	.quad	0xc3e7123456789abc
.globl l3
	.align 16
	.type	l3, @object
	.size	l3, 16
l3:
	.quad	0x0000000000000000
	.quad	0x7fff800000000000
.globl l4
	.align 16
	.type	l4, @object
	.size	l4, 16
l4:
	.quad	0x0000000000000000
	.quad	0xffff800000000000
.globl l5
	.align 16
	.type	l5, @object
	.size	l5, 16
l5:
	.quad	0x0000000000001000
	.quad	0x4063000000000000
.globl l6
	.align 16
	.type	l6, @object
	.size	l6, 16
l6:
	.quad	0x0000000000000001
	.quad	0x407e000000000000
 * check-output-end
 */
