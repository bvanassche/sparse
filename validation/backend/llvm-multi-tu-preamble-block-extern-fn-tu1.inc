int f1(void)
{
	s = 11;
	return get_s() + get_s2();
}

int f1i(void)
{
	extern int get_si(void);
	int (*p)(void) = get_si;

	return p();
}
