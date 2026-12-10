/*
 * IEEE 754 floating-point division by zero yields an infinity with the
 * sign of the dividend XOR the sign of the divisor, 0 / 0 yields a NaN
 * (GCC and Clang use the positive quiet NaN) and a NaN propagates.
 */
float  pinf_f(void) { return 1.0f / 0.0f; }
double pinf_d(void) { return 1.0 / 0.0; }
double ninf_d(void) { return -1.0 / 0.0; }
double nzero_d(void) { return 1.0 / -0.0; }
double nn_d(void) { return -1.0 / -0.0; }
double nan_d(void) { return 0.0 / 0.0; }
long double ninf_l(void) { return -2.0L / 0.0L; }
long double nan_l(void) { return -0.0L / 0.0L; }

/*
 * check-name: float-div-zero
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: fdiv
 * check-output-excludes: -nan
 * check-output-pattern(1): setfval.32 *%r[0-9]* <- inf$
 * check-output-pattern(2): setfval.64 *%r[0-9]* <- inf$
 * check-output-pattern(2): setfval.64 *%r[0-9]* <- -inf$
 * check-output-pattern(1): setfval\\.64 *%r[0-9]* <- nan$
 * check-output-pattern(3): setfval\\.[0-9]* *%r[0-9]* <- -inf$
 * check-output-pattern(2): setfval\\.[0-9]* *%r[0-9]* <- nan$
 *
 * check-error-start
expand/float-div-zero.c:6:35: warning: division by zero
expand/float-div-zero.c:7:34: warning: division by zero
expand/float-div-zero.c:8:35: warning: division by zero
expand/float-div-zero.c:9:35: warning: division by zero
expand/float-div-zero.c:10:33: warning: division by zero
expand/float-div-zero.c:11:33: warning: division by zero
expand/float-div-zero.c:12:41: warning: division by zero
expand/float-div-zero.c:13:40: warning: division by zero
 * check-error-end
 */
