static int s = 10;

static int get_s(void)
{
	return s;
}

static int get_s2(void)
{
	return s + 100;
}

static inline int get_si(void)
{
	return s + 200;
}
