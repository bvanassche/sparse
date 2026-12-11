typedef unsigned _BitInt(128) u128_ce;
typedef _BitInt(128) s128_ce;

constexpr u128_ce over_u64 = (u128_ce)1 << 64;
constexpr unsigned long long bad_u64 = over_u64;

constexpr s128_ce under_s64 = -((s128_ce)1 << 63) - 1;
constexpr long long bad_s64 = under_s64;

/*
 * check-name: constexpr-int128-range-error
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
constexpr-int128-range-error.c:5:40: error: constexpr initializer not representable in target type
constexpr-int128-range-error.c:8:31: error: constexpr initializer not representable in target type
constexpr-int128-range-error.c:5:40: warning: cast truncates bits from constant value (10000000000000000 becomes 0)
constexpr-int128-range-error.c:8:31: warning: cast truncates bits from constant value (ffffffffffffffff7fffffffffffffff becomes 7fffffffffffffff)
 * check-error-end
 */
