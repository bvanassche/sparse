/*
 * Verify constexpr representability checks for 128-bit integer (_BitInt)
 * and binary128 (_Float128) floating-point initializers.
 */
typedef unsigned _BitInt(128) u128;
typedef _BitInt(128) s128;
typedef unsigned _BitInt(100) u100;
typedef _BitInt(100) s100;

constexpr _Float128 q_ok = ((u128)1uwb << 100) + 1uwb;
constexpr _Float128 q_ok2 = ((u128)1uwb << 112) + 1uwb;
constexpr _Float128 q_ok3 = (u128)1uwb << 100;
constexpr double d_ok = (u128)1uwb << 100;
constexpr double d_from_q_ok = q_ok3;
constexpr float f_ok = (u128)1uwb << 127;
constexpr float f_ok2 = ((u128)1uwb << 127) + ((u128)1uwb << 104);
constexpr float f_s128_min = -((s128)1wb << 126) - ((s128)1wb << 126);
constexpr double d_neg_ok = -((s128)1wb << 100);

constexpr double d_bad = ((u128)1uwb << 100) + 1uwb;
constexpr _Float128 q_bad = ((u128)1uwb << 113) + 1uwb;
constexpr double d_from_q_bad = q_ok;
constexpr long double ld_from_q_bad = q_ok;
constexpr float f_bad = ((u128)1uwb << 127) + ((u128)1uwb << 103);
constexpr double d_neg_bad = -(((s128)1wb << 100) + 1wb);
constexpr double d_u100_bad = ((u100)1uwb << 99) + 1uwb;
constexpr double d_s100_bad = -(((s100)1wb << 98) + 1wb);

/*
 * check-name: c23-constexpr-bitint128-float
 * check-command: sparse --arch=x86_64 -std=c23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-bitint128-float.c:20:46: error: constexpr initializer not representable in target type
c23-constexpr-bitint128-float.c:21:49: error: constexpr initializer not representable in target type
c23-constexpr-bitint128-float.c:22:33: error: constexpr initializer not representable in target type
c23-constexpr-bitint128-float.c:23:39: error: constexpr initializer not representable in target type
c23-constexpr-bitint128-float.c:24:45: error: constexpr initializer not representable in target type
c23-constexpr-bitint128-float.c:25:30: error: constexpr initializer not representable in target type
c23-constexpr-bitint128-float.c:26:50: error: constexpr initializer not representable in target type
c23-constexpr-bitint128-float.c:27:31: error: constexpr initializer not representable in target type
 * check-error-end
 */
