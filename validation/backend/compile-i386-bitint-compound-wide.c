/*
 * Compound assignments on sub-width 64-bit and 128-bit _BitInt targets and
 * mixed signed-to-unsigned _BitInt compound divisions/modulos must normalize
 * both the converted LHS and stored result bits to the target/op widths.
 */
long long f_u48(unsigned _BitInt(48) x, unsigned long long d)
{
	x += d;
	return (long long)x;
}

unsigned _BitInt(128) f_u70(unsigned _BitInt(128) in, unsigned _BitInt(128) d)
{
	unsigned _BitInt(70) x = (unsigned _BitInt(70))in;

	x += d;
	return (unsigned _BitInt(128))x;
}

int s7_div_u7(signed _BitInt(7) x)
{
	x /= (unsigned _BitInt(7))7;
	return x;
}

int s8_div_u16(signed _BitInt(8) x)
{
	x /= (unsigned _BitInt(16))7;
	return x;
}

long long s48_div_u48(signed _BitInt(48) x)
{
	x /= (unsigned _BitInt(48))7;
	return x;
}

int s70_div_u70(signed _BitInt(70) *p)
{
	*p /= (unsigned _BitInt(70))7;
	return (int)*p;
}

/*
 * check-name: compile-i386-bitint-compound-wide
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^f_u48:
 * check-output-contains: ^f_u70:
 * check-output-contains: ^s7_div_u7:
 * check-output-contains: andl[[:space:]]*\\$127,
 * check-output-contains: ^s8_div_u16:
 * check-output-contains: ^s48_div_u48:
 * check-output-contains: ^s70_div_u70:
 * check-output-contains: andl[[:space:]]*\\$65535,
 * check-output-pattern(4): andl[[:space:]]*\\$63,
 */
