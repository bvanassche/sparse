enum __bitwise E1 : unsigned short;

static bw1_t id1(bw1_t x)
{
	return x;
}

bw1_t f1_tu1(void)
{
	bw1_t a = g1 | g1;
	bw1_t b = id1(g1);
	return a | b;
}

bw1_t f1_ret_g(void)
{
	return g1;
}

enum __attribute__((bitwise, aligned(16), noderef, address_space(1))) E2 : unsigned short;

int f2_tu1(bw2_t *p)
{
	return _Alignof(bw2_t) + (p != (void *)0);
}

enum __bitwise E3 : unsigned short;

int f3_tu1(bw3_t x)
{
	return (x & g3_fouled) != 0;
}
