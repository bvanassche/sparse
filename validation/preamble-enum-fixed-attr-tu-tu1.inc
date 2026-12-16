enum __attribute__((aligned(16), noderef)) E : unsigned char;

int f1(void)
{
	return _Alignof(g) + sizeof(ga) + hdr_align();
}
