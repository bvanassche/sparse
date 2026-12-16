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

long double f64x_cast_ld(_Float64x x)
{
	return (long double)x;
}

_Float64x q_to_f64x(_Float128 q)
{
	return (_Float64x)q;
}

/*
 * check-name: fp128-ldouble-cast
 * check-command: test-linearize -Wno-decl --arch=x86_64 $file
 *
 * check-output-ignore
 * check-output-pattern(4): fcvtf\\.128
 * check-output-contains: fcmpoeq\\.32
 */
