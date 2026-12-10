struct S_ext { int *p; };

static inline int f_ext_unused(int n)
{
	struct S_ext s = { n };
	extern struct S_ext s;
	return s.p != (void *)0;
}

static inline int f_ext_used(int n)
{
	struct S_ext s = { n };
	extern struct S_ext s;
	return s.p != (void *)0;
}
