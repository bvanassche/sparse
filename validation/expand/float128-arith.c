/*
 * Arithmetic on binary128 constants must be folded with the full 113-bit
 * precision of binary128 and correct rounding, not in host long double, and
 * casts of binary128 constants to integers must use all 113 bits.
 */
typedef unsigned _BitInt(128) u128;
typedef _Float128 Q;

#define P2(n)	((Q)((u128)1uwb << (n)))
#define BIG	((Q)((u128)0x7fffffffffffffffuwb * 4 + 3))

int add_exact(void) { return P2(100) + (Q)1 - P2(100) == 1; }
int sub_cancel(void) { return (Q)0.1 - (Q)0.1 == 0; }
int mul_exact(void) { return (P2(60) + 1) * (P2(50) + 1) == P2(110) + P2(60) + P2(50) + 1; }
int div_third(void) { return (Q)1 / 3 == (Q)0x15555555555555555555555555555uwb / P2(114); }
int div_round(void) { return (Q)1 / 3 * 3 == 1; }
int sum_double(void) { return (Q)0.1 + (Q)0.2 != (Q)0.3; }
int div_zero(void) { return (Q)1 / (Q)0 > P2(127); }
int trunc_s(void) { return (long long)(BIG / 4) == 0x7fffffffffffffffLL; }
int trunc_u(void) { return (unsigned long long)(BIG / 2) == 0xffffffffffffffffULL; }
int trunc_neg(void) { return (int)(-BIG / P2(64)) == -1; }
int f32x_cast(void) { return (_Float32x)0.1 == 0.1; }

constexpr Q q_hi = P2(100) + (Q)1;
constexpr double d_inexact = q_hi + (Q)0;

/*
 * check-name: float128-arith
 * check-command: test-linearize -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(11): ret\\.32 *\\$1$
 * check-output-excludes: ret\\.32 *\\$0$
 *
 * check-error-start
expand/float128-arith.c:25:35: error: constexpr initializer not representable in target type
expand/float128-arith.c:18:34: warning: division by zero
 * check-error-end
 */
