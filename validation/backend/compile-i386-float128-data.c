/*
 * Emit _Float128 static data in the IEEE 754 binary128 format instead of
 * warning about an unsupported floating-point type and emitting zeroes.
 */
_Float128 q1 = 1.5;
_Float128 q2 = -3.25;
_Float128 q3 = 0x1.123456789abcdp+1000;
_Float128 q6 = -0.0;
_Float128 qa[2] = { 2, 7 };
struct s {
	int i;
	_Float128 q;
} qs = { 1, 0x1p-1000 };

/*
 * check-name: compile-i386-float128-data
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: \\.zero[[:space:]]*16
 * check-output-contains: ^[[:space:]]*\\.size[[:space:]]*q1, 16$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x3fff800000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xc000a00000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xd000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x43e7123456789abc$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x8000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4001c00000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x3c17000000000000$
 * check-output-pattern(6): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000000000$
 */
