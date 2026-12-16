unsigned long long test_s128_dead_branch(__int128 a, unsigned long long x)
{
	if (a < 10)
		return 0;
	if (a < 5)
		return 1ULL << 100;
	return x;
}

unsigned long long test_u128_high_const_dead_branch(unsigned __int128 a)
{
	unsigned __int128 hi_a = ((unsigned __int128)1 << 70) | 5ULL;
	unsigned __int128 hi_b = ((unsigned __int128)1 << 69) | 7ULL;

	if (a < hi_a)
		return 1;
	if (a < hi_b)
		return 1ULL << 100;
	return 2;
}

unsigned long long test_bitint70_range(unsigned _BitInt(70) a)
{
	if (a < 64uwb) {
		if (a >= 70uwb)
			return 1ULL << 100;
		return (unsigned long long)a;
	}
	return 0;
}

unsigned long long test_u128_switch_narrow(unsigned __int128 x)
{
	switch (x) {
	case ((unsigned __int128)1 << 80) ... ((unsigned __int128)1 << 81):
		if (x < ((unsigned __int128)1 << 79))
			return 1ULL << 100;
		return 3;
	default:
		return 4;
	}
}

/*
 * check-name: vrp 128-bit integer and _BitInt(>64) ranges (big-endian)
 * check-command: test-linearize --arch=ppc64 -mbig-endian -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: shl\\.64 .*\\$100$
 * check-output-contains: phisrc\\.64 .*\\$3$
 */
