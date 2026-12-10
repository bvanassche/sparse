static inline int tu_hook(int x)
{
	return x + 10;
}
int call_tu1(int x)
{
	return pre_direct(x);
}
