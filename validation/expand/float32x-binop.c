/*
 * _Float32x has the rank of float but the binary64 format of double, so
 * arithmetic on _Float32x constants must be folded in double precision.
 */
typedef _Float32x F;

int add(void) { return (F)0.1 + (F)0.2 == 0.1 + 0.2; }
int sub(void) { return (F)1 - (F)0x1p-40 == 1 - 0x1p-40; }
int mul(void) { return (F)0.1 * (F)3 == 0.1 * 3; }
int div(void) { return (F)1 / (F)3 == 1.0 / 3; }
int flt(void) { return (float)0.1f + (float)0.2f == (float)(0.1f + 0.2f); }

/*
 * check-name: float32x-binop
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(5): ret\\.32 *\\$1$
 * check-output-excludes: ret\\.32 *\\$0$
 */
