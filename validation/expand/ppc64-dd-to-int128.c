constexpr long double dd_odd = 0x1p80L + 0x1p28L;
_Static_assert((unsigned __int128)dd_odd == (((unsigned __int128)1 << 80) + (1ULL << 28)), "dd odd taint");

typedef unsigned _BitInt(128) u128;
typedef signed _BitInt(128) s128;

int test_dd_fold_in_range(void)
{
	return (unsigned _BitInt(128))((unsigned __int128)(0x1p127L + 1.0L)) == (((u128)1uwb << 127) + 1uwb) &&
	       (unsigned _BitInt(128))((unsigned __int128)(0x1p128L - 1.0L)) == ~(u128)0uwb &&
	       (unsigned _BitInt(128))((unsigned __int128)(0x1p128L - 0.5L)) == ~(u128)0uwb &&
	       (unsigned _BitInt(128))((unsigned __int128)(0x1p128L - 0x1p-1074L)) == ~(u128)0uwb &&
	       (unsigned _BitInt(128))((unsigned __int128)(0x1p128L - 0x1p74L)) == (~(u128)0uwb - ((u128)1uwb << 74) + 1uwb) &&
	       (unsigned _BitInt(128))((unsigned __int128)(long double)(~(u128)0uwb & ~((u128)0x3fffffuwb))) == (~(u128)0uwb & ~((u128)0x3fffffuwb)) &&
	       (unsigned _BitInt(128))(0x1p128L - 1.0L) == ~(u128)0uwb &&
	       (s128)((__int128)(-0x1p127L - 0.5L)) == -((s128)1wb << 126) - ((s128)1wb << 126);
}

unsigned __int128 test_dd_ovf_u128(void)
{
	return (unsigned __int128)0x1p128L;
}

__int128 test_dd_ovf_s128(void)
{
	constexpr long double ld = 0x1p128L - 1.0L;
	return (__int128)ld;
}

unsigned _BitInt(127) test_dd_ovf_u127(void)
{
	return (unsigned _BitInt(127))(0x1p128L - 1.0L);
}

/*
 * check-name: ppc64-dd-to-int128
 * check-command: test-linearize --arch=ppc64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$1$
 * check-output-pattern(2): fcvtu\.128
 * check-output-pattern(1): fcvts\.128
 */
