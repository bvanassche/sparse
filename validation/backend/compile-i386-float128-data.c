/*
 * Emit _Float128 static data in the IEEE 754 binary128 format instead of
 * warning about an unsupported floating-point type and emitting zeroes.
 */
_Float128 q1 = 1.5;
_Float128 q2 = -3.25;
_Float128 q3 = 0x1.123456789abcdp+1000;
_Float128 q4 = 1.0 / 0.0;
_Float128 q5 = 0.0 / 0.0;
_Float128 q6 = -0.0;
_Float128 qa[2] = { 2, 7 };
struct s {
	int i;
	_Float128 q;
} qs = { 1, 0x1p-1000 };

/*
 * check-name: compile-i386-float128-data
 * check-command: compile --arch=i386 -Wno-decl $file | grep -v '[.]ident'
 *
 * check-output-start
	.file	"compile-i386-float128-data.c"
.globl q1
	.data
	.align 16
	.type	q1, @object
	.size	q1, 16
q1:
	.quad	0x0000000000000000
	.quad	0x3fff800000000000
.globl q2
	.align 16
	.type	q2, @object
	.size	q2, 16
q2:
	.quad	0x0000000000000000
	.quad	0xc000a00000000000
.globl q3
	.align 16
	.type	q3, @object
	.size	q3, 16
q3:
	.quad	0xd000000000000000
	.quad	0x43e7123456789abc
.globl q4
	.align 16
	.type	q4, @object
	.size	q4, 16
q4:
	.quad	0x0000000000000000
	.quad	0x7fff000000000000
.globl q5
	.align 16
	.type	q5, @object
	.size	q5, 16
q5:
	.quad	0x0000000000000000
	.quad	0x7fff800000000000
.globl q6
	.align 16
	.type	q6, @object
	.size	q6, 16
q6:
	.quad	0x0000000000000000
	.quad	0x8000000000000000
.globl qa
	.align 16
	.type	qa, @object
	.size	qa, 32
qa:
	.quad	0x0000000000000000
	.quad	0x4000000000000000
	.quad	0x0000000000000000
	.quad	0x4001c00000000000
.globl qs
	.align 16
	.type	qs, @object
	.size	qs, 32
qs:
	.long	1
	.zero	12
	.quad	0x0000000000000000
	.quad	0x3c17000000000000
 * check-output-end
 *
 * check-error-start
backend/compile-i386-float128-data.c:8:20: warning: division by zero
backend/compile-i386-float128-data.c:9:20: warning: division by zero
 * check-error-end
 */
