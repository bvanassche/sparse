static double d1 = 0x1.0;
static float f1 = 0x1.0f;
static double d2 = 0x.8;
static long double ld1 = 0x1.0l;
static double d3 = 0x1.e2;
static float f2 = 0X1.0F;
static double d4 = 0x1'2.0;

static double ok1 = 0x1.0p0;
static float ok2 = 0x.8p0f;
static long double ok3 = 0x1.p0L;

/*
 * check-name: hex-float-no-exp-error
 * check-command: sparse -std=c23 -Wsparse-error -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
hex-float-no-exp-error.c:1:20: error: constant 0x1.0 is not a valid number
hex-float-no-exp-error.c:2:19: error: constant 0x1.0f is not a valid number
hex-float-no-exp-error.c:3:20: error: constant 0x.8 is not a valid number
hex-float-no-exp-error.c:4:26: error: constant 0x1.0l is not a valid number
hex-float-no-exp-error.c:5:20: error: constant 0x1.e2 is not a valid number
hex-float-no-exp-error.c:6:19: error: constant 0X1.0F is not a valid number
hex-float-no-exp-error.c:7:20: error: constant 0x1'2.0 is not a valid number
 * check-error-end
 */
