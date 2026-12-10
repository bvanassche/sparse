/*
 * Verify constexpr integer and _Float128 representability checks for 128-bit
 * IBM double-double long double on ppc64.
 */
typedef unsigned _BitInt(128) u128;

constexpr u128 exact_u128 = ((u128)1uwb << 127) | 1uwb;
constexpr long double dd_exact_u128 = exact_u128;

constexpr u128 bad_u128 = ((u128)1uwb << 127) | ((u128)1uwb << 74) | 1uwb;
constexpr long double dd_bad_u128 = bad_u128;

constexpr _Float128 exact_q_for_dd = ((u128)1uwb << 112) + 1uwb;
constexpr long double dd_exact_q = exact_q_for_dd;

constexpr _Float128 inexact_q_for_dd = ((u128)1uwb << 112) + ((u128)1uwb << 58) + 1uwb;
constexpr long double dd_inexact_q = inexact_q_for_dd;

constexpr _Float128 sub_dd_f1 = (_Float128)0x1p-1074 / (_Float128)2.0;
constexpr long double dd_sub_bad1 = sub_dd_f1;

constexpr _Float128 sub_dd_f2 = (_Float128)0x1p-1022 * (_Float128)0x1p-100;
constexpr long double dd_sub_bad2 = sub_dd_f2;

constexpr _Float128 non_b128_q1 = (_Float128)1e400L;
constexpr long double dd_overflow_q1 = non_b128_q1;

constexpr _Float128 non_b128_q2 = (_Float128)0x1p-2000L;
constexpr long double dd_underflow_q2 = non_b128_q2;

/*
 * check-name: c23-constexpr-ppc64-double-double
 * check-command: sparse --arch=ppc64 -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-ppc64-double-double.c:11:37: error: constexpr initializer not representable in target type
c23-constexpr-ppc64-double-double.c:17:38: error: constexpr initializer not representable in target type
c23-constexpr-ppc64-double-double.c:20:37: error: constexpr initializer not representable in target type
c23-constexpr-ppc64-double-double.c:23:37: error: constexpr initializer not representable in target type
c23-constexpr-ppc64-double-double.c:26:40: error: constexpr initializer not representable in target type
c23-constexpr-ppc64-double-double.c:29:41: error: constexpr initializer not representable in target type
 * check-error-end
 */
