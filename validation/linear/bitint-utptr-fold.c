int cmp_s63(signed _BitInt(63) x)
{
	return (void *)x == (int *)x;
}

int cmp_u63(unsigned _BitInt(63) x)
{
	return (void *)x == (int *)x;
}

int cmp_s48(signed _BitInt(48) x)
{
	return (void *)x == (int *)x;
}

int cmp_const_neg1(signed _BitInt(63) a)
{
	signed _BitInt(63) v = (a - a) - 1wb;
	return (void *)v == (int *)v;
}

/*
 * check-name: bitint-utptr-fold
 * check-command: test-linearize -m64 -std=c23 -Wno-decl -Wno-int-to-pointer-cast $file
 *
 * check-output-ignore
 * check-output-returns: 1
 */
