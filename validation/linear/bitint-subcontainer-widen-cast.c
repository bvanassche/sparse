int s5_or_s8(signed _BitInt(5) x)
{
	return ((signed char)(x | (signed _BitInt(5))-1)) == -1;
}

unsigned int s5_or_u8(signed _BitInt(5) x)
{
	return (unsigned char)(x | (signed _BitInt(5))-1);
}

int u5_lt_32(unsigned _BitInt(5) x)
{
	return ((unsigned char)x) < 32;
}

int cmp_and_sub(int cond, signed _BitInt(5) y)
{
	signed char a;

	if (cond & 0)
		a = 1;
	else
		a = 20;
	signed _BitInt(5) b = y & (signed _BitInt(5))15;
	return a < b;
}

int cmp_or_sub(int cond, signed _BitInt(5) y)
{
	signed char a;

	if (cond & 0)
		a = 1;
	else
		a = -20;
	signed _BitInt(5) b = y | (signed _BitInt(5))-16;
	return a < b;
}

int cmp_and_sub_inrange(int cond, signed _BitInt(5) y)
{
	signed char a;

	if (cond & 0)
		a = 1;
	else
		a = 10;
	signed _BitInt(5) b = y & (signed _BitInt(5))15;
	return a < b;
}

int cmp_or_sub_inrange(int cond, signed _BitInt(5) y)
{
	signed char a;

	if (cond & 0)
		a = 1;
	else
		a = -10;
	signed _BitInt(5) b = y | (signed _BitInt(5))-16;
	return a < b;
}

/*
 * check-name: bitint-subcontainer-widen-cast
 * check-command: test-linearize -m64 -std=c23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(3): ret\\.32 *\\$1$
 * check-output-pattern(1): ret\\.32 *\\$0$
 * check-output-pattern(1): ret\\.32 *\\$255$
 * check-output-contains: setgt\\.32 .*\\$10$
 * check-output-contains: setge\\.32 .*\\$0xfffffff7$
 */
