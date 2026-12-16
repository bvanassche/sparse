enum __attribute__((bitwise, aligned(16), noderef)) E : unsigned char {
	E1 = 1,
};

enum __attribute__((bitwise)) E_nf {
	ENF1 = 1LL << 40,
};

unsigned long tu1_use(void)
{
	return sizeof(struct Box) + sizeof(g_box) + sizeof(g_e) + sizeof(g_nf);
}
