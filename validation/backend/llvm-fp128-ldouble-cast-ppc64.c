_Float128 ld_to_q(long double x)
{
	return (_Float128)x;
}

long double q_to_ld(_Float128 q)
{
	return (long double)q;
}

int cmp_ld_q(long double x, _Float128 q)
{
	return x == q;
}

_Float128 add_ld_q(long double x, _Float128 q)
{
	return x + q;
}

/*
 * check-name: llvm-fp128-ldouble-cast-ppc64
 * check-command: sparse-llvm-dis -Wno-decl --arch=ppc64 $file
 *
 * check-output-ignore
 * check-output-contains: define fp128 @ld_to_q(ppc_fp128
 * check-output-contains: define ppc_fp128 @q_to_ld(fp128
 * check-output-contains: fptrunc ppc_fp128 .* to double
 * check-output-contains: fptrunc fp128 .* to double
 * check-output-contains: fcmp oeq fp128
 * check-output-contains: fadd fp128
 * check-output-excludes: alloca
 * check-output-excludes: bitcast ppc_fp128
 */
