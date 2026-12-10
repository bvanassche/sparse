/*
 * Convert 128-bit integer static initializers directly to the target
 * IEEE 754 format with exact round-to-nearest-even without double-rounding
 * through host long double or truncating _Float128 precision.
 */
double d_dr = ((unsigned __int128)1 << 93) + ((unsigned __int128)1 << 40) + 1;
double d_tie_even = ((unsigned __int128)1 << 93) + ((unsigned __int128)1 << 40);
double d_tie_odd = ((unsigned __int128)1 << 93) +
		   ((unsigned __int128)1 << 41) + ((unsigned __int128)1 << 40);
float f_dr = ((unsigned __int128)1 << 93) + ((unsigned __int128)1 << 69) + 1;
float f_tie_even = ((unsigned __int128)1 << 93) + ((unsigned __int128)1 << 69);
float f_tie_odd = ((unsigned __int128)1 << 93) +
		  ((unsigned __int128)1 << 70) + ((unsigned __int128)1 << 69);
float f_max = ~(unsigned __int128)0;
float f_fltmax_lo = ((unsigned __int128)0xffffff << 104) +
		    ((unsigned __int128)1 << 103) - 1;
float f_fltmax_hi = ((unsigned __int128)0xffffff << 104) +
		    ((unsigned __int128)1 << 103);
float f_i128min = (__int128)((unsigned __int128)1 << 127);
float f_i128max = (__int128)(((unsigned __int128)1 << 127) - 1);
double d_llmin = (-9223372036854775807LL - 1);
long double ld_dr = ((unsigned __int128)1 << 120) +
		    ((unsigned __int128)1 << 56) + 1;
long double ld_i128min = (__int128)((unsigned __int128)1 << 127);
_Float128 q_exact = ((unsigned __int128)1 << 100) + 1;
_Float128 q_round = ((unsigned __int128)1 << 127) +
		    ((unsigned __int128)1 << 14) + 1;
_Float128 q_tie_even = ((unsigned __int128)1 << 127) +
		       ((unsigned __int128)1 << 14);
_Float128 q_tie_odd = ((unsigned __int128)1 << 127) +
		      ((unsigned __int128)1 << 15) +
		      ((unsigned __int128)1 << 14);
_Float128 q_neg_exact = -((__int128)(((unsigned __int128)1 << 100) + 1));
_Float128 q_neg_cast = -(_Float128)(((unsigned __int128)1 << 100) + 1);
_Float128 q_zero = (unsigned __int128)0;
_Float128 q_one = (unsigned __int128)1;
_Float128 q_m1 = (__int128)-1;
float f_dblcast = (float)(double)(((unsigned __int128)1 << 93) +
				  ((unsigned __int128)1 << 69) + 1);
double d_from_q = (_Float128)(((unsigned __int128)1 << 127) +
			      ((unsigned __int128)1 << 74) + 1);
double d_direct_127 = ((unsigned __int128)1 << 127) +
		      ((unsigned __int128)1 << 74) + 1;

/*
 * check-name: compile-i386-float-int128
 * check-command: compile --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x45c0000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x45c0000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x45c0000000000002$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x6e000001$
 * check-output-pattern(2): ^[[:space:]]*\\.long[[:space:]]*0x6e000000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x6e000002$
 * check-output-pattern(2): ^[[:space:]]*\\.long[[:space:]]*0x7f800000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x7f7fffff$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0xff000000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x7f000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xc3e0000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x8000000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0x4077$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x8000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0xc07e$
 * check-output-pattern(3): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000001000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x4063000000000000$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0xc063000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000000001$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000000002$
 * check-output-pattern(3): ^[[:space:]]*\\.quad[[:space:]]*0x407e000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.zero[[:space:]]*16$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x3fff000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xbfff000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x47e0000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x47e0000000000001$
 */
