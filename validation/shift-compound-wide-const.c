/*
 * Constant compound-shift counts wider than the LHS must not be narrowed before
 * linearization: preserve negative-count vs overflow diagnostics, prevent CSE
 * merging of signed negative and unsigned overflow counts, and warn on
 * out-of-range >32-bit unsigned counts.
 */
int f_neg128(int x)
{
	x <<= (__int128)-1;
	return x;
}

unsigned long long f_pos2_63(unsigned long long x)
{
	x <<= (__int128)0x8000000000000000ULL;
	return x;
}

int f_cse_same(int x)
{
	int a = x, b = x;

	a <<= (__int128)-1;
	b <<= (unsigned __int128)0xffffffffULL;
	return a + b;
}

unsigned int f_u64_trunc(unsigned int x)
{
	x <<= 0x100000001ULL;
	return x;
}

unsigned int f_u128_trunc(unsigned int x)
{
	x <<= (unsigned __int128)0x100000000ULL;
	return x;
}

int f_ok128(int x)
{
	x <<= (__int128)2;
	return x;
}

/*
 * check-name: shift-compound-wide-const
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: shl\\.32 .*, \\$-1$
 * check-output-contains: shl\\.32 .*, \\$0xffffffff$
 * check-output-contains: shl\\.32 .*, \\$2$
 * check-error-start
shift-compound-wide-const.c:9:16: warning: shift count is negative (-1)
shift-compound-wide-const.c:15:16: warning: shift too big (9223372036854775807) for type unsigned long long
shift-compound-wide-const.c:23:16: warning: shift count is negative (-1)
shift-compound-wide-const.c:24:16: warning: shift too big (4294967295) for type int
shift-compound-wide-const.c:30:15: warning: shift too big (4294967297) for type unsigned int
shift-compound-wide-const.c:36:16: warning: shift too big (4294967296) for type unsigned int
 * check-error-end
 */
