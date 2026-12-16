unsigned _BitInt(40) f_clhs(unsigned long long c)
{
	return (unsigned _BitInt(40))1 << ((c ^ c) | 0x8000000000ULL);
}

unsigned _BitInt(33) f_u33(unsigned _BitInt(33) x, unsigned long long c)
{
	return x << ((c ^ c) | 0x100000000ULL);
}

/*
 * check-name: vrp-shift-mid-width-sign
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 *
 * check-error-start
optim/vrp-shift-mid-width-sign.c:3:54: warning: shift too big (549755813888) for type unsigned _BitInt(40)
optim/vrp-shift-mid-width-sign.c:8:32: warning: shift too big (4294967296) for type unsigned _BitInt(33)
 * check-error-end
 */
