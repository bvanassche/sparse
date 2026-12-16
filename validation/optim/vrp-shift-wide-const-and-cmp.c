/*
 * 1. Wrapping exact-constant OP_SHL / OP_SUB / OP_ADD in VRP must still track
 *    exact constant values for wide _BitInt shift counts.
 * 2. Shift counts produced by OP_BINCMP (such as 64-bit or 8-bit comparisons)
 *    must use the comparison result width rather than the compared operand
 *    width so VRP folds and diagnoses shifts uniformly.
 */
unsigned int neg_bi70_shift(unsigned int x)
{
	return x << -((signed _BitInt(70))1wb << 64);
}

unsigned int neg_bi70_lit(unsigned int x)
{
	return x << -18446744073709551616wb;
}

unsigned int fold_cmp_u64(unsigned long long a, unsigned long long b)
{
	unsigned int r = 1u << (a == b);

	if (r > 2)
		return 99;
	return r;
}

unsigned _BitInt(1) warn_cmp_u64(unsigned _BitInt(1) x,
				 unsigned long long a, unsigned long long b)
{
	if (a == b)
		return x << (a == b);
	return 0uwb;
}

/*
 * check-name: vrp-shift-wide-const-and-cmp
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: \$99
 * check-error-start
optim/vrp-shift-wide-const-and-cmp.c:10:21: warning: shift count is negative (-9223372036854775808)
optim/vrp-shift-wide-const-and-cmp.c:15:21: warning: shift count is negative (-9223372036854775808)
optim/vrp-shift-wide-const-and-cmp.c:31:35: warning: shift too big (1) for type unsigned _BitInt(1)
 * check-error-end
 */
