unsigned long long test_subcontainer_load_eq0(signed _BitInt(5) *p)
{
	signed _BitInt(5) b = *p;

	if (b)
		return (unsigned long long)b + 100ULL;
	if (b != 0)
		return 1ULL << 100;
	return (unsigned long long)b;
}

unsigned long long test_subcontainer_trunc_narrow(unsigned int x)
{
	unsigned _BitInt(5) b = x;

	if (b < 10uwb) {
		unsigned int y = b;

		if (y >= 10U)
			return 1ULL << 100;
		return y;
	}
	return 0;
}

unsigned long long test_subcontainer_widen_zero_refine(unsigned _BitInt(3) x)
{
	signed _BitInt(7) y = x;

	if (!y) {
		if (x != 0uwb)
			return 1ULL << 100;
	}
	return y;
}

unsigned long long test_subcontainer_pun_preserve(void)
{
	union {
		unsigned char c;
		unsigned _BitInt(5) b;
	} u;

	u.c = 0x20;
	if (u.b)
		return 1;
	return 0;
}

/*
 * check-name: vrp handles sub-container _BitInt semantic widths
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: shl\\.
 * check-output-contains: load\\.8
 * check-output-pattern(2): phisrc\\.64 .*\\$0$
 */
