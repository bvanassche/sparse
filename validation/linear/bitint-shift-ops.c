static unsigned int shl_u32_mask_allones(unsigned int a)
{
	return a << (0ULL ^ ~0U);
}

static unsigned long long shl_u64_u32_max(unsigned long long a)
{
	return a << 0xffffffffUL;
}

static unsigned __int128 shl_u128_huge(unsigned __int128 a)
{
	return a << 0x180000000ULL;
}

static unsigned _BitInt(5) shl_bi5_neg(unsigned _BitInt(5) x)
{
	return x << -1;
}

static unsigned _BitInt(5) shl_bi5_big(unsigned _BitInt(5) x)
{
	return x << 5;
}

static unsigned _BitInt(128) lsr_bi128_neg(unsigned _BitInt(128) x)
{
	return x >> -1;
}

static unsigned _BitInt(128) lsr_bi128_assign(unsigned _BitInt(128) x)
{
	x >>= 128;
	return x;
}

static _BitInt(128) asr_bi128_neg(_BitInt(128) x)
{
	return x >> -1;
}

static _BitInt(128) shl_bi128_neg(_BitInt(128) x)
{
	return x << -1;
}

/*
 * check-name: wide and 32-bit shift count ops
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
linear/bitint-shift-ops.c:3:27: warning: shift count is negative (-1)
linear/bitint-shift-ops.c:8:21: warning: shift too big (4294967295) for type unsigned long long
linear/bitint-shift-ops.c:13:21: warning: shift too big (6442450944) for type unsigned __int128
linear/bitint-shift-ops.c:18:21: warning: shift count is negative (-1)
linear/bitint-shift-ops.c:23:21: warning: shift too big (5) for type unsigned _BitInt(5)
linear/bitint-shift-ops.c:28:21: warning: shift count is negative (-1)
linear/bitint-shift-ops.c:33:15: warning: shift too big (128) for type unsigned _BitInt(128)
linear/bitint-shift-ops.c:39:21: warning: shift count is negative (-1)
linear/bitint-shift-ops.c:44:21: warning: shift count is negative (-1)
 * check-error-end
 */
