enum __attribute__((aligned(16))) G : unsigned char;

_Static_assert(sizeof(bw_t) == 8, "TU1 unsigned long long");

bw_t f1(bw_t x)
{
	return x | A;
}

int c1(bw_t x)
{
	return x == A;
}
