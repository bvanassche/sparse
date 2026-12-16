extern double side_fn(void);

float elvis_f(float x)
{
	return x ?: 2.0f;
}

double elvis_d(double x)
{
	return x ?: 2.0;
}

_Float128 elvis_q(_Float128 x)
{
	return x ?: (_Float128)2.0;
}

double elvis_expr(double a, double b)
{
	return (a + b) ?: 2.0;
}

double elvis_short_cond(double x)
{
	return x ?: side_fn();
}

/*
 * check-name: llvm-float-elvis
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: fcmp une float %ARG1\., 0\.000000e\+00
 * check-output-contains: select i1 .*, double %ARG1\., double 2\.000000e\+00
 * check-output-contains: select i1 .*, fp128 %ARG1\\., fp128 \\(2\\.000000e+00\\|0xL00000000000000004000000000000000\\)
 * check-output-excludes: store i1
 */
