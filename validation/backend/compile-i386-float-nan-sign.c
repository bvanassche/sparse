/*
 * Preserve the sign bit of negated NaNs when emitting static floating-point
 * data in the x87 extended and IEEE 754 binary128 formats, matching float
 * and double. Evaluating both (inf - inf) and -(inf - inf) produces one
 * positive NaN and one negative NaN regardless of the host's default NaN
 * sign.
 */
float f_nan_a = 1e5000f - 1e5000f;
float f_nan_b = -(1e5000f - 1e5000f);
double d_nan_a = 1e5000 - 1e5000;
double d_nan_b = -(1e5000 - 1e5000);
long double ld_nan_a = 1e5000L - 1e5000L;
long double ld_nan_b = -(1e5000L - 1e5000L);
_Float128 q_nan_a = 1e5000 - 1e5000;
_Float128 q_nan_b = -(1e5000 - 1e5000);

/*
 * check-name: compile-i386-float-nan-sign
 * check-command: compile --arch=i386 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0x7fc00000$
 * check-output-pattern(1): ^[[:space:]]*\\.long[[:space:]]*0xffc00000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x7ff8000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xfff8000000000000$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0xc000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0x7fff$
 * check-output-pattern(1): ^[[:space:]]*\\.value[[:space:]]*0xffff$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0x7fff800000000000$
 * check-output-pattern(1): ^[[:space:]]*\\.quad[[:space:]]*0xffff800000000000$
 */
