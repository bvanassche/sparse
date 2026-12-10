/*
 * Folded 128-bit integer (_BitInt(65..128)) casts to IEEE 754 floating-point
 * types must round directly to the target format without double-rounding
 * through host long double, and must preserve 113-bit binary128 precision.
 */
typedef unsigned _BitInt(128) u128;
typedef _BitInt(128) s128;
typedef unsigned _BitInt(100) u100;
typedef _BitInt(100) s100;

double d_dr = ((u128)1uwb << 93) + ((u128)1uwb << 40) + 1uwb;
double d_tie_even = ((u128)1uwb << 93) + ((u128)1uwb << 40);
double d_u100_dr = ((u100)1uwb << 99) + ((u100)1uwb << 46) + 1uwb;
double d_s100_neg = -(((s100)1wb << 98) + ((s100)1wb << 45) + 1wb);
double d_chain = (double)(_Float128)(((u128)1uwb << 93) +
				     ((u128)1uwb << 40) + 1uwb);
float f_dr = ((u128)1uwb << 93) + ((u128)1uwb << 69) + 1uwb;
float f_max = ~(u128)0uwb;
float f_min = -((s128)1wb << 126) - ((s128)1wb << 126);
long double ld_dr = ((u128)1uwb << 120) + ((u128)1uwb << 56) + 1uwb;
_Float128 q_exact = ((u128)1uwb << 100) + 1uwb;
_Float128 q_neg = -(_Float128)(((u128)1uwb << 100) + 1uwb);
constexpr _Float128 q_ce = ((u128)1uwb << 100) + 1uwb;
_Float128 q_from_ce = q_ce;

/*
 * check-name: compile-i386-float-bitint128-folded
 * check-command: compile --arch=x86_64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0x45c0000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x45c0000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4620000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xc610000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x6e000001$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x7f800000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0xff000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x8000000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0x4077$
 * check-output-pattern(4): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000001000$
 * check-output-pattern(3): ^[[:space:]]*\\.quad[[:space:]]*0x4063000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xc063000000000000$
 */
