enum E;

void *f1(void)
{
	extern enum E g_shared;
	return &g_shared;
}

void *f2(void)
{
	extern enum E g_shared;
	return &g_shared;
}
