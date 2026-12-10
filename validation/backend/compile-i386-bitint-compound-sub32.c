/*
 * Compound assignments on sub-32-bit _BitInt targets with a wider RHS must
 * normalize the stored and returned bits to the target width (both direct and
 * indirect lvalues).
 */
int f_u7(unsigned _BitInt(7) x, int d)
{
	x += d;
	return (int)x;
}

int f_u7_or(unsigned _BitInt(7) x)
{
	x |= 0x80;
	return (int)x;
}

int f_u7_indir(unsigned _BitInt(7) *p, int d)
{
	*p += d;
	return (int)*p;
}

int f_s7(signed _BitInt(7) x, int d)
{
	x += d;
	return (int)x;
}

/*
 * check-name: compile-i386-bitint-compound-sub32
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^f_u7:
 * check-output-contains: ^f_u7_or:
 * check-output-contains: ^f_u7_indir:
 * check-output-contains: ^f_s7:
 * check-output-pattern(14): andl[[:space:]]*\\$127,
 * check-output-contains: shll[[:space:]]*\\$25,
 * check-output-contains: sarl[[:space:]]*\\$25,
 */
