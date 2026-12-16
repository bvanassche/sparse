enum __attribute__((bitwise)) E {
	E_BIG = 0x100000000ULL,
};

unsigned long t1(void)
{
	return sizeof(enum E);
}

enum E call1(void)
{
	return ext_fn(ext_e);
}
