static inline int tu_hook(int x)
{
	return x + 100;
}

int f2(int x)
{
	return caller(x) + rec(1) + pure_caller(x);
}
