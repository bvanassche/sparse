extern inline __attribute__((gnu_inline)) int foo_blk(void)
{
	return 1;
}

extern inline __attribute__((gnu_inline)) int bar_bf(void)
{
	return 1;
}

extern inline __attribute__((gnu_inline)) int baz_fb(void)
{
	return 1;
}

int qux_df(void)
{
	return 1;
}

int dup_ni(void)
{
	return 1;
}

int dup_self(void)
{
	extern int dup_self(void);
	return 1;
}
