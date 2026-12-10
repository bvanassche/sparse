static int counter(void)
{
	static int c = 10;
	static int *p = &c;

	return ++(*p);
}

static int counter_multihop(void)
{
	static int m = 20;
	static int *mp = &m;
	static int **mpp = &mp;

	return ++(**mpp);
}

static inline int counter_inline(void)
{
	static int ic = 30;
	static int *ip = &ic;

	return ++(*ip);
}
