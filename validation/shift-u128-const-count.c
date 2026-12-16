unsigned int shl_u128_hi(unsigned int a)
{
	return a << (unsigned __int128)0x80000000ULL;
}

unsigned int shl_u128_max32(unsigned int a)
{
	return a << (unsigned __int128)0xffffffffULL;
}

unsigned int shl_u128_cse(unsigned int a)
{
	unsigned int r1 = a << (unsigned __int128)0xffffffffULL;
	unsigned int r2 = a << (unsigned int)0xffffffffU;

	return r1 + r2;
}

unsigned int shl_s128_max32(unsigned int a)
{
	return a << (__int128)0xffffffffULL;
}

unsigned int shl_s65_hi(unsigned int a)
{
	return a << (signed _BitInt(65))0x80000000ULL;
}

unsigned int shl_s128_cse(unsigned int a)
{
	unsigned int r1 = a << (__int128)0xffffffffULL;
	unsigned int r2 = a << (unsigned int)0xffffffffU;

	return r1 + r2;
}

unsigned __int128 shl_assign_u128_big(unsigned __int128 x)
{
	x <<= (1ULL << 32) + 1ULL;
	return x;
}

/*
 * check-name: shift-u128-const-count
 * check-command: test-linearize -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(8): shl\.32
 *
 * check-error-start
shift-u128-const-count.c:3:22: warning: shift too big (2147483648) for type unsigned int
shift-u128-const-count.c:8:22: warning: shift too big (4294967295) for type unsigned int
shift-u128-const-count.c:13:33: warning: shift too big (4294967295) for type unsigned int
shift-u128-const-count.c:14:33: warning: shift count is negative (-1)
shift-u128-const-count.c:21:22: warning: shift too big (4294967295) for type unsigned int
shift-u128-const-count.c:26:22: warning: shift too big (2147483648) for type unsigned int
shift-u128-const-count.c:31:33: warning: shift too big (4294967295) for type unsigned int
shift-u128-const-count.c:32:33: warning: shift count is negative (-1)
shift-u128-const-count.c:39:28: warning: shift too big (4294967297) for type unsigned __int128
 * check-error-end
 */
