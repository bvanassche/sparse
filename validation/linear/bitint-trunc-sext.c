int trunc_sext_bitint31(int z)
{
	signed _BitInt(31) x = (z - z) - 1wb;
	return (int)(long long)x;
}

long long trunc_sext_bitint63(long long z)
{
	signed _BitInt(63) x = (z - z) - 1wb;
	return (long long)(__int128)x;
}

signed char trunc_sext_bitint7(int z)
{
	signed _BitInt(7) x = (z - z) - 1wb;
	return (signed char)(int)x;
}

unsigned int trunc_zext_u31(unsigned int z)
{
	unsigned _BitInt(31) x = ~(unsigned _BitInt(31))(z ^ z);
	return (unsigned int)(unsigned long long)x;
}

int runtime_sext_31(int z, int w)
{
	signed _BitInt(31) x = z - w;
	return (int)(long long)x;
}

int runtime_s5_cmp(signed _BitInt(5) y)
{
	return ((signed char)(int)(y | (signed _BitInt(5))-16)) < -20;
}

/*
 * check-name: bitint-trunc-sext
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(1): ret\.32 *\$0xffffffff$
 * check-output-pattern(1): ret\.64 *\$-1$
 * check-output-pattern(1): ret\.8 *\$255$
 * check-output-pattern(1): ret\.32 *\$0x7fffffff$
 * check-output-contains: sext\.32
 * check-output-contains: sext\.8
 * check-output-excludes: ret\.32 *\$1$
 */
