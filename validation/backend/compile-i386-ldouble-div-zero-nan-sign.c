/*
 * Verify that negated 0 / 0 NaNs preserve their negative sign bit for
 * arm64 binary128 long double and _Float128 static initializers.
 */
long double ld_pnan = 0.0L / 0.0L;
long double ld_nnan = -(0.0L / 0.0L);
_Float128 q_pnan = 0.0 / 0.0;
_Float128 q_nnan = -(0.0 / 0.0);

/*
 * check-name: compile-i386-ldouble-div-zero-nan-sign
 * check-command: compile --arch=arm64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: \\.zero
 * check-output-pattern(4): ^[[:space:]]*\\.quad[[:space:]]*0x0000000000000000$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0x7fff800000000000$
 * check-output-pattern(2): ^[[:space:]]*\\.quad[[:space:]]*0xffff800000000000$
 *
 * check-error-start
backend/compile-i386-ldouble-div-zero-nan-sign.c:5:28: warning: division by zero
backend/compile-i386-ldouble-div-zero-nan-sign.c:6:30: warning: division by zero
backend/compile-i386-ldouble-div-zero-nan-sign.c:7:24: warning: division by zero
backend/compile-i386-ldouble-div-zero-nan-sign.c:8:26: warning: division by zero
 * check-error-end
 */
