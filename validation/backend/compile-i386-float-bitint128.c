/*
 * Convert unfolded _BitInt(128) static initializers on 32-bit i386 directly
 * to the target IEEE 754 format with exact round-to-nearest-even.
 */
#define U128(x) ((((unsigned _BitInt(128))(-1)) & 0) + (x))

double d_dr = U128(((unsigned _BitInt(128))1 << 93) +
		   ((unsigned _BitInt(128))1 << 40) + 1);
double d_tie_even = U128(((unsigned _BitInt(128))1 << 93) +
			 ((unsigned _BitInt(128))1 << 40));
float f_dr = U128(((unsigned _BitInt(128))1 << 93) +
		  ((unsigned _BitInt(128))1 << 69) + 1);
float f_max = U128(~(unsigned _BitInt(128))0);
float f_min = (signed _BitInt(128))U128((unsigned _BitInt(128))1 << 127);
long double ld_dr = U128(((unsigned _BitInt(128))1 << 120) +
			 ((unsigned _BitInt(128))1 << 56) + 1);
_Float128 q_exact = U128(((unsigned _BitInt(128))1 << 100) + 1);
_Float128 q_neg = -((signed _BitInt(128))U128(
			((unsigned _BitInt(128))1 << 100) + 1));

/*
 * check-name: compile-i386-float-bitint128
 * check-command: compile --arch=i386 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x45c0000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x45c0000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x6e000001$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x7f800000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0xff000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x8000000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0x4077$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000001000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4063000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xc063000000000000$
 */
