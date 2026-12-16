/*
 * VRP constant shift-count replacement must preserve negative vs overflow
 * classification after simplify_cast() collapses OP_TRUNC(OP_SEXT/OP_ZEXT) on
 * both PSEUDO_REG and PSEUDO_ARG, and must unwrap collapsed OP_TRUNC(OP_TRUNC)
 * without folding UB wide shift counts to valid small counts.
 */
extern int ext(void);

unsigned int f_sext_reg(unsigned int x)
{
	int a = ext();
	long long s = a;

	if (a != -1)
		return 0;
	x <<= s;
	return x;
}

unsigned int f_sext_arg(unsigned int x, int a)
{
	long long s = a;

	if (a != -1)
		return 0;
	x <<= s;
	return x;
}

unsigned int f_zext_reinterp(unsigned int x, int a)
{
	unsigned int u = a;
	long long s = u;

	if (a != -1)
		return 0;
	x <<= s;
	return x;
}

unsigned int f_sext_unsigned_dst(unsigned int x, int a)
{
	unsigned long long s = a;

	if (a != -1)
		return 0;
	x <<= s;
	return x;
}

unsigned int f_trunc_trunc_ub(unsigned __int128 a, unsigned int x)
{
	unsigned long long s = a;

	if (a != 0x100000001ULL)
		return 0;
	x <<= s;
	return x;
}

unsigned int f_trunc_trunc_ok(unsigned __int128 a, unsigned int x)
{
	unsigned long long s = a;

	if (a != (((unsigned __int128)1 << 64) | 1))
		return 0;
	x <<= s;
	return x;
}

/*
 * check-name: vrp-shift-collapsed-cast
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): shl\\.32 .*, \\$-1$
 * check-output-pattern(1): shl\\.32 .*, \\$1$
 * check-error-start
optim/vrp-shift-collapsed-cast.c:16:15: warning: shift count is negative (-1)
optim/vrp-shift-collapsed-cast.c:26:15: warning: shift count is negative (-1)
optim/vrp-shift-collapsed-cast.c:37:15: warning: shift too big (32) for type unsigned int
optim/vrp-shift-collapsed-cast.c:47:15: warning: shift too big (32) for type unsigned int
optim/vrp-shift-collapsed-cast.c:57:15: warning: shift too big (4294967297) for type unsigned int
 * check-error-end
 */
