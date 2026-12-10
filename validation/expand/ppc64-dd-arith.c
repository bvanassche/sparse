typedef unsigned _BitInt(128) u128;

long double fold_dd_add(void)
{
	return (1.0L + 0x1p-80L) - 1.0L;
}

int fold_dd_ne(void)
{
	return (1.0L + 0x1p-80L) != 1.0L;
}

int fold_dd_mul_eq(void)
{
	long double x = 1.0L + 0x1p-40L;
	return ((x * x) - 1.0L - 0x1p-39L) == 0x1p-80L;
}

int fold_dd_div_eq(void)
{
	return ((1.0L + 0x1p-80L) / 2.0L - 0.5L) == 0x1p-81L;
}

int fold_dd_neg_eq(void)
{
	return (-(1.0L + 0x1p-80L) + 1.0L) == -0x1p-80L;
}

int fold_dd_gap128_diff(void)
{
	long double d = ((u128)1uwb << 127) | 1uwb;
	long double h = (u128)1uwb << 127;
	return (int)(d - h);
}

/*
 * check-name: ppc64-dd-arith
 * check-command: test-linearize --arch=ppc64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: setfval\\.128 *%r[0-9]* <- 8\\.271806e-25$
 * check-output-pattern(5): ret\\.32 *\\$1$
 */
