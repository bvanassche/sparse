static int tu_hook(int x);
static int pre_b(int x);
static int pre_direct(int x)
{
	return tu_hook(x) + 1;
}
static int pre_a(int x)
{
	return pre_b(x) * 2;
}
static int pre_b(int x)
{
	return tu_hook(x) + 3;
}
static inline int pre_inl(int x)
{
	return pre_a(x) + 100;
}
