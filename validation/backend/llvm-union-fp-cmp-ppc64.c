union U {
	long double ld;
	_Float128 f128;
};

int cmp_pun_eq(long double ld, _Float128 x)
{
	union U u;

	u.ld = ld;
	return u.f128 == x;
}

int cmp_pun_lt(long double ld, _Float128 x)
{
	union U u;

	u.f128 = x;
	return u.ld < ld;
}

int cmp_phi_pun(int c, long double ld, _Float128 x, _Float128 y)
{
	union U u;

	if (c)
		u.ld = ld;
	else
		u.f128 = y;
	return u.f128 == x;
}

int cbr_pun(long double ld)
{
	union U u;

	u.ld = ld;
	if (u.f128)
		return 1;
	return 0;
}

_Float128 ret_pun(long double ld, _Float128 x)
{
	union U u;

	u.ld = ld;
	return u.f128 + x;
}

/*
 * check-name: llvm-union-fp-cmp-ppc64
 * check-command: sparse-llvm-dis -Wno-decl --arch=ppc64 $file
 *
 * check-output-ignore
 * check-output-contains: fcmp oeq fp128
 * check-output-contains: fcmp olt ppc_fp128
 * check-output-contains: fcmp une fp128
 * check-output-contains: store ppc_fp128
 * check-output-contains: load fp128
 * check-output-contains: fadd fp128
 */
