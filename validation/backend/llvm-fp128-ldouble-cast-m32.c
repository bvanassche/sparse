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

long double q_to_f64x_ld(_Float128 q)
{
	return (_Float64x)q;
}

_Float128 f64x_to_q(_Float64x x)
{
	return x;
}

/*
 * check-name: llvm-fp128-ldouble-cast-m32
 * check-command: sparse-llvm-dis -Wno-decl --arch=i386 $file
 *
 * check-output-ignore
 * check-output-contains: define fp128 @ld_to_q(x86_fp80
 * check-output-contains: define x86_fp80 @q_to_ld(fp128
 * check-output-pattern(4): fpext x86_fp80 .* to fp128
 * check-output-pattern(2): fptrunc fp128 .* to x86_fp80
 * check-output-contains: fcmp oeq fp128
 * check-output-contains: fadd fp128
 * check-output-excludes: alloca
 */
