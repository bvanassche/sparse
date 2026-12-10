/*
 * Verify that negated 0 / 0 NaNs preserve their negative sign bit across
 * float, double, x87 long double and _Float128 static initializers.
 */
float f_pnan = 0.0f / 0.0f;
float f_nnan = -(0.0f / 0.0f);
double d_pnan = 0.0 / 0.0;
double d_nnan = -(0.0 / 0.0);
long double ld_pnan = 0.0L / 0.0L;
long double ld_nnan = -(0.0L / 0.0L);
_Float128 q_pnan = 0.0 / 0.0;
_Float128 q_nnan = -(0.0 / 0.0);

/*
 * check-name: compile-i386-float-div-zero-nan-sign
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
 *
 * check-error-start
backend/compile-i386-float-div-zero-nan-sign.c:5:21: warning: division by zero
backend/compile-i386-float-div-zero-nan-sign.c:6:23: warning: division by zero
backend/compile-i386-float-div-zero-nan-sign.c:7:21: warning: division by zero
backend/compile-i386-float-div-zero-nan-sign.c:8:23: warning: division by zero
backend/compile-i386-float-div-zero-nan-sign.c:9:28: warning: division by zero
backend/compile-i386-float-div-zero-nan-sign.c:10:30: warning: division by zero
backend/compile-i386-float-div-zero-nan-sign.c:11:24: warning: division by zero
backend/compile-i386-float-div-zero-nan-sign.c:12:26: warning: division by zero
 * check-error-end
 */
