static int g = 10;

static int bump_g(void)
{
	extern int g;

	return ++g;
}

static inline int ibump_g(void)
{
	extern int g;

	return ++g;
}

static int call_ibump_g(void)
{
	return ibump_g();
}

static int t;

static int bump_t(void)
{
	extern int t;

	return ++t;
}

static struct S {
	int x;
} st;

static inline struct S *iget_p_st(void)
{
	extern struct S st;
	static struct S *p = &st;

	return p;
}
