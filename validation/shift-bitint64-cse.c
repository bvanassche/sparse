/*
 * unsigned _BitInt(64) shift counts >= 2^63 and unsigned _BitInt(32) shift
 * counts >= 2^31 are positive overflow counts and must stay in a distinct CSE
 * bucket from negative counts so CSE does not merge them and drop diagnostics.
 */
unsigned int cse_u64_bitint_then_i128_neg(unsigned int x)
{
	unsigned int a = x << (unsigned _BitInt(64))~0ULL;
	unsigned int b = x << (__int128)-1;

	return a + b;
}

unsigned int cse_i128_neg_then_u64_bitint(unsigned int x)
{
	unsigned int a = x << (__int128)-1;
	unsigned int b = x << (unsigned _BitInt(64))~0ULL;

	return a + b;
}

unsigned int cse_u64_bitint_then_u64_neg(unsigned int x)
{
	unsigned int a = x << (unsigned _BitInt(64))~0ULL;
	unsigned int b = x << ~0ULL;

	return a + b;
}

unsigned int cse_u64_bitint_msb(unsigned int x)
{
	unsigned int a = x << (unsigned _BitInt(64))(1ULL << 63);
	unsigned int b = x << (1ULL << 63);

	return a + b;
}

unsigned int cse_u32_bitint_msb(unsigned int x)
{
	unsigned int a = x << (unsigned _BitInt(32))0x80000000uwb;
	unsigned int b = x << (_BitInt(32))0x80000000uwb;

	return a + b;
}

/*
 * check-name: shift-bitint64-cse
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
shift-bitint64-cse.c:8:32: warning: shift too big (18446744073709551615) for type unsigned int
shift-bitint64-cse.c:9:32: warning: shift count is negative (-1)
shift-bitint64-cse.c:16:32: warning: shift count is negative (-1)
shift-bitint64-cse.c:17:32: warning: shift too big (18446744073709551615) for type unsigned int
shift-bitint64-cse.c:24:32: warning: shift too big (18446744073709551615) for type unsigned int
shift-bitint64-cse.c:25:31: warning: shift count is negative (-1)
shift-bitint64-cse.c:32:32: warning: shift too big (9223372036854775808) for type unsigned int
shift-bitint64-cse.c:33:37: warning: shift count is negative (-9223372036854775808)
shift-bitint64-cse.c:40:32: warning: shift too big (2147483648) for type unsigned int
shift-bitint64-cse.c:41:32: warning: shift count is negative (-2147483648)
 * check-error-end
 */
