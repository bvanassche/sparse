/*
 * Verify Motorola 68881 80-bit extended (in 96 bits) long double format on m68k:
 * 64-bit significand precision, range [-16382, 16383], binary128 inexact
 * rejection when > 64 significant bits.
 */
typedef unsigned _BitInt(128) u128;

constexpr _Float128 q_half = 1.5;
constexpr _Float128 q_64 = ((u128)1uwb << 63) | 1uwb;
constexpr _Float128 q_65 = ((u128)1uwb << 64) | 1uwb;
constexpr _Float128 q_101 = ((u128)1uwb << 100) + 1uwb;

constexpr long double ok_half = q_half;
constexpr long double ok_64 = q_64;
constexpr long double ok_u128 = ((u128)1uwb << 63) | 1uwb;
constexpr long double ok_zero = (_Float128)0.0;

constexpr long double bad_65 = q_65;
constexpr long double bad_u128 = ((u128)1uwb << 64) | 1uwb;
constexpr long double bad_101 = q_101;

int check_ok(void)
{
	return 1 / (ok_64 == (long double)((1ULL << 63) + 1ULL));
}

int check_div0(void)
{
	return 1 / (ok_64 != (long double)((1ULL << 63) + 1ULL));
}

/*
 * check-name: c23-constexpr-m68k-ldouble
 * check-command: sparse --arch=m68k -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-m68k-ldouble.c:18:32: error: constexpr initializer not representable in target type
c23-constexpr-m68k-ldouble.c:19:53: error: constexpr initializer not representable in target type
c23-constexpr-m68k-ldouble.c:20:33: error: constexpr initializer not representable in target type
c23-constexpr-m68k-ldouble.c:29:18: warning: division by zero
 * check-error-end
 */
