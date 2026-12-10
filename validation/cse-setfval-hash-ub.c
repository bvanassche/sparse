/*
 * Hashing OP_SETFVAL for non-binary128 floating-point constants (negative,
 * huge, Inf, NaN) in cse.c must not cast fvalue to an integer type (UB under
 * UBSan -fsanitize=float-cast-overflow).
 */
long double f_cse_specials(void)
{
	long double a = -1.5L;
	long double b = 1e300L;
	long double c = 1e5000L;
	long double d = __builtin_nanl("");
	long double e = -0.0L;
	return a + b + c + d + e;
}

double f_cse_neg_zero(int k)
{
	double x = -0.0;
	double y = +0.0;
	return k ? x : y;
}

/*
 * check-name: cse-setfval-hash-ub
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: setfval\\.
 * check-output-pattern(1): setfval\\.64 .*<- -0\\.0
 * check-output-pattern(1): setfval\\.64 .*<- 0\\.0
 */
