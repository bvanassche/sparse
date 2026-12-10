/*
 * Verify 128-bit constexpr integer scalar boundary checks normalize hi bits
 * accurately without spurious "not representable in target type" errors.
 */
typedef unsigned _BitInt(128) u128_ce;
typedef signed _BitInt(128) s128_ce;

constexpr u128_ce ok_u64max_128 = ((u128_ce)1 << 64) - 1;
constexpr unsigned long long ok_u64 = ok_u64max_128;
_Static_assert(ok_u64 == ~0ULL, "u128 -> u64 boundary");

constexpr s128_ce ok_s64min_128 = -((s128_ce)1 << 63);
constexpr long long ok_s64 = ok_s64min_128;
_Static_assert(ok_s64 == (-9223372036854775807LL - 1LL), "s128 -> s64 min");

/*
 * check-name: c23-constexpr-int128-bounds
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
