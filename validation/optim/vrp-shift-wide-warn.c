struct pts_wide {
	unsigned char level;
};

static unsigned __int128 vrp_shl_u128_big(unsigned __int128 x, int s)
{
	if (s == 200)
		return x << s;
	return 0;
}

static unsigned __int128 vrp_shl_u128_neg_u32(struct pts_wide *pts,
					      unsigned __int128 x)
{
	unsigned int isz = pts->level * 9U + 12U;

	if (pts->level != 0)
		return 0;
	return x << (12U - isz - 1U);
}

static unsigned _BitInt(70) vrp_shl_bi70_big(unsigned _BitInt(70) x, int s)
{
	if (s == 70)
		return x << s;
	return 0;
}

static __int128 vrp_shr_s128_big(__int128 x, __int128 s)
{
	if (s == 150)
		return x >> s;
	return 0;
}

static unsigned __int128 vrp_shl_u128_sel(int c)
{
	unsigned __int128 a = 1;
	int s = c ? 200 : 200;

	return a << s;
}

static unsigned __int128 vrp_shl_u128_neg_s32(struct pts_wide *pts,
					      unsigned __int128 x)
{
	int isz = pts->level * 9 + 12;

	if (pts->level != 0)
		return 0;
	return x << (12 - isz - 1);
}

/*
 * check-name: vrp keeps warnings for >64-bit invalid shifts
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
optim/vrp-shift-wide-warn.c:8:29: warning: shift too big (200) for type unsigned __int128
optim/vrp-shift-wide-warn.c:19:34: warning: shift too big (4294967295) for type unsigned __int128
optim/vrp-shift-wide-warn.c:25:29: warning: shift too big (70) for type unsigned _BitInt(70)
optim/vrp-shift-wide-warn.c:32:29: warning: shift too big (150) for type __int128
optim/vrp-shift-wide-warn.c:41:21: warning: shift too big (200) for type unsigned __int128
optim/vrp-shift-wide-warn.c:51:33: warning: shift count is negative (-1)
 * check-error-end
 */
