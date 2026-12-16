#define force __attribute__((force))

_Bool f_int(int x)
{
	return (force _Bool)x;
}

_Bool f_shl8(int x)
{
	return (force _Bool)(x << 8);
}

_Bool f_ll(long long x)
{
	return (force _Bool)x;
}

_Bool f_b24(signed _BitInt(24) x)
{
	return (force _Bool)x;
}

_Bool f_b65(unsigned _BitInt(65) x)
{
	return (force _Bool)x;
}

_Bool f_flt(float x)
{
	return (force _Bool)x;
}

_Bool f_dbl(double x)
{
	return (force _Bool)x;
}

_Bool f_ldbl(long double x)
{
	return (force _Bool)x;
}

struct bf {
	unsigned int b : 3;
	signed int sb : 3;
	signed int s1 : 1;
	_Bool bb : 1;
};

_Bool f_bf_u3(struct bf s)
{
	return (force _Bool)s.b;
}

_Bool f_bf_s3(struct bf s)
{
	return (force _Bool)s.sb;
}

_Bool f_bf_s1(struct bf s)
{
	return (force _Bool)s.s1;
}

_Bool f_bf_ptr(struct bf *p)
{
	return (force _Bool)p->sb;
}

/*
 * check-name: compile-i386-bool-force-cast
 * check-command: compile -m32 -std=gnu23 -Wno-decl -Wno-one-bit-signed-bitfield $file
 *
 * check-output-ignore
 * check-output-contains: ^f_int:
 * check-output-contains: ^f_shl8:
 * check-output-contains: ^f_ll:
 * check-output-contains: ^f_b24:
 * check-output-contains: ^f_b65:
 * check-output-contains: ^f_flt:
 * check-output-contains: ^f_dbl:
 * check-output-contains: ^f_ldbl:
 * check-output-contains: ^f_bf_u3:
 * check-output-contains: ^f_bf_s3:
 * check-output-contains: ^f_bf_s1:
 * check-output-contains: ^f_bf_ptr:
 * check-output-pattern(12): setnz[[:space:]]*%al
 * check-output-contains: shll[[:space:]]*\\$8,
 * check-output-contains: sarl[[:space:]]*\\$8,
 * check-output-contains: andl[[:space:]]*\\$1,
 * check-output-pattern(2): andl[[:space:]]*\\$2147483647,
 * check-output-contains: andl[[:space:]]*\\$32767,
 * check-output-excludes: floating point support
 */
