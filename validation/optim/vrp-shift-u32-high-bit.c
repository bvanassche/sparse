int f_u40_ff(int x, unsigned _BitInt(40) s)
{
	if (s == 0xffffffffULL)
		return x << s;
	return 0;
}

int f_u40_hi(int x, unsigned _BitInt(40) s)
{
	if (s == 0x100000000ULL)
		return x << s;
	return 0;
}

int f_ull_ff(int x, unsigned long long s)
{
	if (s == 0xffffffffULL)
		return x << s;
	return 0;
}

unsigned _BitInt(32) f_u32_hi(unsigned _BitInt(32) x, unsigned int s)
{
	if (s == 0x80000000U)
		return x << s;
	return 0;
}

/*
 * check-name: vrp-shift-u32-high-bit
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
optim/vrp-shift-u32-high-bit.c:4:29: warning: shift too big (32) for type int
optim/vrp-shift-u32-high-bit.c:11:29: warning: shift too big (4294967296) for type int
optim/vrp-shift-u32-high-bit.c:18:29: warning: shift too big (32) for type int
optim/vrp-shift-u32-high-bit.c:25:29: warning: shift too big (32) for type unsigned _BitInt(32)
 * check-error-end
 */
