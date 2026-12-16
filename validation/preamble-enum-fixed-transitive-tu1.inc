enum __attribute__((aligned(16), noderef, address_space(1))) E : unsigned char;

int use1(void)
{
	return _Alignof(g_bw) + _Alignof(g_s) + hdr_bw_align();
}
