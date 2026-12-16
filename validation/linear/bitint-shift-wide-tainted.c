static unsigned __int128 shl_u128_big(unsigned __int128 x)
{
	return x << 200;
}

static __int128 shr_s128_neg(__int128 x)
{
	return x >> -1LL;
}

static __int128 shr_s128_neg_int(__int128 x)
{
	return x >> -1;
}

static unsigned _BitInt(65) shl_u65_big(unsigned _BitInt(65) x)
{
	return x << 65;
}

static unsigned _BitInt(128) shl_u128_bi_neg(unsigned _BitInt(128) x)
{
	return x << -1LL;
}

/*
 * check-name: wide tainted shift warnings
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
linear/bitint-shift-wide-tainted.c:3:21: warning: shift too big (200) for type unsigned __int128
linear/bitint-shift-wide-tainted.c:8:21: warning: shift count is negative (-1)
linear/bitint-shift-wide-tainted.c:13:21: warning: shift too big (4294967295) for type __int128
linear/bitint-shift-wide-tainted.c:18:21: warning: shift too big (65) for type unsigned _BitInt(65)
linear/bitint-shift-wide-tainted.c:23:21: warning: shift count is negative (-1)
 * check-error-end
 */
