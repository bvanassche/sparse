/*
 * Conservative probes in expr_truth_value() and expand_constexpr_initializer()
 * must clone the probed expression so live floating-point divisions by zero
 * in conditional conditions and wrapped constexpr initializers still emit
 * "division by zero" once during normal expansion while still folding.
 */
int f_tern(void)
{
	return (1.0 / 0.0) ? 1 : 2;
}

int f_tern_nan(void)
{
	return (0.0 / 0.0) ? 1 : 2;
}

double f_elvis(void)
{
	return (1.0 / 0.0) ?: 2.0;
}

int f_cmp_tern(void)
{
	return ((1.0 / 0.0) > 0.0) ? 1 : 2;
}

double f_dead_tern(void)
{
	return 0 ? (1.0 / 0.0) : 2.0;
}

int f_uneval(void)
{
	return (int)sizeof(1.0 / 0.0) +
	       (int)sizeof((1.0 / 0.0) ? 1 : 2) +
	       (int)sizeof(({ constexpr double x = -(1.0 / 0.0); x; }));
}

void f_if0(double *p)
{
	if (0)
		*p = 1.0 / 0.0;
}

constexpr double ce_direct = 1.0 / 0.0;
constexpr double ce_neg = -(1.0 / 0.0);
constexpr double ce_sub = (1.0 / 0.0) - (1.0 / 0.0);
constexpr double ce_ref = ce_neg;

double use_all(void)
{
	return ce_direct + ce_neg + ce_sub + ce_ref;
}

/*
 * check-name: float-div-zero-warn
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: fdiv
 * check-output-contains: setfval\\.64 *%r[0-9]* <- inf$
 * check-output-pattern(3): ret\\.32 *\\$1$
 *
 * check-error-start
expand/float-div-zero-warn.c:9:21: warning: division by zero
expand/float-div-zero-warn.c:14:21: warning: division by zero
expand/float-div-zero-warn.c:19:21: warning: division by zero
expand/float-div-zero-warn.c:24:22: warning: division by zero
expand/float-div-zero-warn.c:42:26: warning: division by zero
expand/float-div-zero-warn.c:45:34: warning: division by zero
expand/float-div-zero-warn.c:46:33: warning: division by zero
expand/float-div-zero-warn.c:47:32: warning: division by zero
expand/float-div-zero-warn.c:47:46: warning: division by zero
 * check-error-end
 */
