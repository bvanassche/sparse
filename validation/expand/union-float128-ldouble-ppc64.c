static const union UF {
	_Float128 q;
	long double ld;
} uf_q = { .q = (_Float128)1.5 },
  uf_ld = { .ld = 1.5L };

static const union UD {
	double d;
	_Float32x fx;
} ud = { .d = 1.5 };

int uf_q_as_ld_eq(void)
{
	return uf_q.ld == 1.5L;
}

int uf_ld_as_q_eq(void)
{
	return uf_ld.q == (_Float128)1.5;
}

int ud_eq(void)
{
	return ud.fx == 1.5;
}

/*
 * check-name: union-float128-ldouble-ppc64
 * check-command: test-linearize --arch=ppc64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): load\.128
 * check-output-pattern(1): ret\.32 *\$1$
 * check-output-excludes: ret\.32 *\$0$
 */
