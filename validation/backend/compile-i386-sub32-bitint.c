/*
 * Verify compile-i386 normalizes upper padding bits of sub-32-bit _BitInt(N)
 * results after binary arithmetic, unary ~/-, and ++/-- operations.
 */

int add_u7(unsigned _BitInt(7) a, unsigned _BitInt(7) b)
{
	return (int)(unsigned _BitInt(7))(a + b);
}

int add_s7(_BitInt(7) a, _BitInt(7) b)
{
	return (int)(_BitInt(7))(a + b);
}

int not_u7(unsigned _BitInt(7) a)
{
	return (int)(unsigned _BitInt(7))(~a);
}

int neg_s7(_BitInt(7) a)
{
	return (int)(_BitInt(7))(-a);
}

int add_s24(_BitInt(24) a, _BitInt(24) b)
{
	return (int)(a + b);
}

int not_u24(unsigned _BitInt(24) a)
{
	return (int)(~a);
}

int inc_u7(unsigned _BitInt(7) a)
{
	return (int)(++a);
}

int inc_s7(_BitInt(7) a)
{
	return (int)(++a);
}

int dec_u24(unsigned _BitInt(24) a)
{
	return (int)(--a);
}

/*
 * check-name: compile-i386-sub32-bitint
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: andl[[:space:]]*\\$127,
 * check-output-contains: andl[[:space:]]*\\$16777215,
 * check-output-contains: shll[[:space:]]*\\$25,
 * check-output-contains: sarl[[:space:]]*\\$25,
 * check-output-contains: shll[[:space:]]*\\$8,
 * check-output-contains: sarl[[:space:]]*\\$8,
 */
