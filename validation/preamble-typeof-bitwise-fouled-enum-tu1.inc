enum __attribute__((aligned(16))) E2 : unsigned short;

bw2_t f1_tu1(bw2_t x)
{
	return (x & C_M) | mask_c(x) | use_a(x) | (x | A_M);
}
