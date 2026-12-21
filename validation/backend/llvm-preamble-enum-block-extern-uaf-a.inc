void *tu1_g(void)
{
	extern enum E g_x;
	return &g_x;
}

void *tu1_fn(void)
{
	extern enum E ext_fn(enum E);
	return (void *)ext_fn;
}
