static unsigned int sh_vrp_wide(unsigned int x, unsigned long long n)
{
	if (n == 0x100000001ULL)
		return x << n;
	return 0;
}

static unsigned int sh_vrp_big64(unsigned int x, unsigned long long n)
{
	if (n == 0x180000000ULL)
		return x << n;
	return 0;
}

static unsigned int sh_const_wide(unsigned int x)
{
	return (1U << 0x100000001ULL) + x;
}

static unsigned int sh_bi_neg(unsigned int x)
{
	return x << ((signed _BitInt(20))-1);
}

/*
 * check-name: vrp-shift-wide-const
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
optim/vrp-shift-wide-const.c:4:29: warning: shift too big (4294967297) for type unsigned int
optim/vrp-shift-wide-const.c:11:29: warning: shift too big (6442450944) for type unsigned int
optim/vrp-shift-wide-const.c:17:23: warning: shift too big (4294967297) for type unsigned int
optim/vrp-shift-wide-const.c:22:23: warning: shift count is negative (-1)
 * check-error-end
 */
