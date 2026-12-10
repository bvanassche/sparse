struct S { int *p; };

static inline int dup_inl_f(int n)
{
	struct S s = { n };
	struct S s;
	return s.p != (void *)0;
}

static inline int dup_inl_ext(void)
{
	extern double x;
	int x = 1;
	return x;
}

static inline int dup_inl_stat(void)
{
	static int y = 1;
	int y = 2;
	return y;
}

static inline int dup_inl_auto_stat(int n)
{
	struct S s = { n };
	static struct S s;
	return s.p != (void *)0;
}
