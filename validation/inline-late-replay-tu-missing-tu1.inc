static inline int tu_hook(int x)
{
	return x + 10;
}

int f1(int x)
{
	return caller(x) + rec(x);
}
