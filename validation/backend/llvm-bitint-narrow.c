/*
 * Narrow _BitInt(N) runtime arithmetic, casts, and unary '~'/'-' must be
 * normalized to N bits rather than retaining garbage in upper storage bits.
 */
_BitInt(7) add7(_BitInt(7) a, _BitInt(7) b)
{
	return a + b;
}

unsigned _BitInt(7) udiv7(unsigned _BitInt(7) a, unsigned _BitInt(7) b)
{
	return a / b;
}

_BitInt(7) cast_narrow_wrap(int x)
{
	return (_BitInt(7))x;
}

unsigned _BitInt(7) not_u7(unsigned _BitInt(7) x)
{
	return ~x;
}

_BitInt(7) neg_s7(_BitInt(7) x)
{
	return -x;
}

/*
 * check-name: llvm-bitint-narrow
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(11): trunc i8 .* to i7
 * check-output-pattern(6): sext i7 .* to i8
 * check-output-pattern(5): zext i7 .* to i8
 */
