static unsigned _BitInt(24) u32_to_u24(unsigned int x)
{
	return (unsigned _BitInt(24))x;
}

static unsigned _BitInt(10) s12_to_u10(signed _BitInt(12) x)
{
	return (unsigned _BitInt(10))x;
}

static signed _BitInt(12) u12_to_s12(unsigned _BitInt(12) x)
{
	return (signed _BitInt(12))x;
}

static unsigned _BitInt(12) s12_to_u12(signed _BitInt(12) x)
{
	return (unsigned _BitInt(12))x;
}

static unsigned _BitInt(12) u10_to_u12(unsigned _BitInt(10) x)
{
	return (unsigned _BitInt(12))x;
}

static unsigned _BitInt(5) s3_to_u5(signed _BitInt(3) x)
{
	return (unsigned _BitInt(5))x;
}

static unsigned _BitInt(70) s65_to_u70(signed _BitInt(65) x)
{
	return (unsigned _BitInt(70))x;
}

static unsigned int u24_to_u32(unsigned _BitInt(24) x)
{
	return (unsigned int)x;
}

static long long s24_to_s64(signed _BitInt(24) x)
{
	return (long long)x;
}

/*
 * check-name: bitint-cast-diag
 * check-command: sparse -m64 -v -std=c23 -Wno-decl $file
 *
 * check-error-start
linear/bitint-cast-diag.c:3:38: warning: cast drops bits
linear/bitint-cast-diag.c:8:38: warning: cast drops bits
linear/bitint-cast-diag.c:13:36: warning: cast changes sign
linear/bitint-cast-diag.c:18:38: warning: cast changes sign
 * check-error-end
 */
