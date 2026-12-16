struct pts_live {
	unsigned char level;
};

unsigned long long test_live_tainted_neg(struct pts_live *pts,
					 unsigned long long v)
{
	unsigned int isz = pts->level * 9U + 12U;

	if (pts->level != 0)
		return 0;
	return v << (12U - isz - 1U);
}

unsigned long long test_live_tainted_big(struct pts_live *pts,
					 unsigned long long v)
{
	unsigned int isz = pts->level * 9U + 12U;

	if (pts->level != 0)
		return 0;
	return v << (60U + isz);
}

unsigned int test_live_wrapped_u64_count(unsigned int a)
{
	unsigned int r = 1U;

	if (a == 1U)
		r = a << 0x100000001ULL;
	return r;
}

unsigned _BitInt(5) test_live_bitint5_count(unsigned _BitInt(5) a)
{
	unsigned _BitInt(5) r = 1;

	if (a == 1)
		r = a << 33;
	return r;
}

unsigned long long test_live_tainted_neg_signed(struct pts_live *pts,
						unsigned long long v)
{
	int isz = pts->level * 9 + 12;

	if (pts->level != 0)
		return 0;
	return v << (12 - isz - 1);
}

unsigned long long test_live_tainted_u32_msb(unsigned long long v,
					     unsigned int s)
{
	if (s == 0x80000000U)
		return v << s;
	return 0;
}

/*
 * check-name: vrp keeps warnings for reachable invalid shifts
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
optim/vrp-shift-live-warn.c:12:34: warning: shift too big (4294967295) for type unsigned long long
optim/vrp-shift-live-warn.c:22:28: warning: shift too big (72) for type unsigned long long
optim/vrp-shift-live-warn.c:30:26: warning: shift too big (4294967297) for type unsigned int
optim/vrp-shift-live-warn.c:39:26: warning: shift too big (33) for type unsigned _BitInt(5)
optim/vrp-shift-live-warn.c:50:33: warning: shift count is negative (-1)
optim/vrp-shift-live-warn.c:57:29: warning: shift too big (2147483648) for type unsigned long long
 * check-error-end
 */
