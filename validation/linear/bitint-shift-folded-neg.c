unsigned int f_b5(signed _BitInt(5) x)
{
	signed _BitInt(5) s = (x - x) - 1wb;

	return 1U << s;
}

unsigned long long f_b32(signed _BitInt(32) x)
{
	signed _BitInt(32) s = (x - x) - 1wb;

	return 1ULL << s;
}

unsigned int f_b5_phi(int c)
{
	signed _BitInt(5) s;

	if (c)
		s = -1wb;
	else
		s = -1wb;
	return 1U << s;
}

unsigned int f_u5_ok(unsigned _BitInt(5) x)
{
	unsigned _BitInt(5) s = (x - x) + 31uwb;

	return 1U << s;
}

unsigned int f_b5_chain_ok(unsigned int x)
{
	return (x << (signed _BitInt(5))10) << (signed _BitInt(5))10;
}

/*
 * check-name: bitint-shift-folded-neg
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 *
 * check-error-start
linear/bitint-shift-folded-neg.c:5:22: warning: shift count is negative (-1)
linear/bitint-shift-folded-neg.c:12:24: warning: shift count is negative (-1)
linear/bitint-shift-folded-neg.c:23:22: warning: shift count is negative (-1)
 * check-error-end
 */
