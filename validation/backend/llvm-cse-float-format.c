void fneg_both(_Float128 x, long double *out_ld, _Float128 *out_q)
{
	union { long double ld; _Float128 q; } u;

	u.q = x;
	*out_ld = -u.ld;
	*out_q = -u.q;
}

int fcmp_both(long double x, int *out_q)
{
	union { long double ld; _Float128 q; } u;

	u.ld = x;
	*out_q = (u.q == u.q);
	return (u.ld == u.ld);
}

/*
 * check-name: llvm-cse-float-format
 * check-command: sparse-llvm-dis --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: fneg x86_fp80
 * check-output-contains: fneg fp128
 * check-output-contains: fcmp oeq x86_fp80
 * check-output-contains: fcmp oeq fp128
 */
