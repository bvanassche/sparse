/*
 * Verify full IBM double-double precision in constexpr, casts, arithmetic,
 * unary operators, comparisons, and dereferences on ppc64.
 */
typedef unsigned _BitInt(128) u128;

constexpr long double gap128 = ((u128)1uwb << 127) | 1uwb;
constexpr _Float128 bad_b128 = gap128;

constexpr long double hi_127 = (u128)1uwb << 127;
constexpr long double gap_diff = gap128 - hi_127;
constexpr long long trunc_gap = (long long)gap_diff;

constexpr long double one_plus_eps = 1.0L + 0x1p-80L;
constexpr long double factor = 1.0L + 0x1p-40L;
constexpr long double sq = factor * factor;
constexpr long double half = one_plus_eps / 2.0L;

_Static_assert(trunc_gap == 1, "cast to int64 after sub");

int check_all_ok(void)
{
	return 1 / (gap_diff == 1.0L &&
		    one_plus_eps != 1.0L &&
		    one_plus_eps - 1.0L == 0x1p-80L &&
		    sq - 1.0L - 0x1p-39L == 0x1p-80L &&
		    half - 0.5L == 0x1p-81L &&
		    -one_plus_eps + 1.0L == -0x1p-80L &&
		    +one_plus_eps != 1.0L &&
		    !(0.0L) && !!one_plus_eps &&
		    !(0x1p-800L - 0x1p-800L));
}

int check_div0_sub(void)
{
	return 1 / ((one_plus_eps - 1.0L) != 0x1p-80L);
}

int check_div0_gap(void)
{
	return 1 / ((gap128 - hi_127) != 1.0L);
}

/*
 * check-name: c23-constexpr-ppc64-dd-ops
 * check-command: sparse --arch=ppc64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
c23-constexpr-ppc64-dd-ops.c:8:32: error: constexpr initializer not representable in target type
c23-constexpr-ppc64-dd-ops.c:36:18: warning: division by zero
c23-constexpr-ppc64-dd-ops.c:41:18: warning: division by zero
 * check-error-end
 */
