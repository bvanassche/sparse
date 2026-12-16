/*
 * 1. Verify symbol_tag_origin() unwraps uncollapsed SYM_RESTRICT -> SYM_ENUM
 *    -> enum_tag_restrict so TU0 bitwise-typedef globals match TU1 bitwise
 *    enum values before the typedef itself is re-examined.
 * 2. Verify evaluate_compare() uses same_restrict_type() so comparing a TU0
 *    nocast bitwise global with a TU1 value of the same typedef does not
 *    emit spurious -Wnocast warnings.
 */
enum __attribute__((bitwise)) E : unsigned short {
	E0 = 1,
};

enum __attribute__((aligned(16))) F : unsigned int;

void use_before_bw_e(void)
{
	g_bw = E0;
	(void)(g_bw == E0);
	(void)(g_bw & ~E0);
	(void)((~g_bw) & (~E0));
}

int cmp_same(bw_nc x, bw_nc y)
{
	return x == y;
}

int cmp_tu0(bw_nc x)
{
	return (g_nc == x) + (x == g_nc);
}

/*
 * check-name: preamble-tu0-restrict-uncollapsed-and-nocast
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-restrict-uncollapsed-and-nocast.inc preamble-tu0-restrict-uncollapsed-and-nocast-tu0.inc $file
 */
