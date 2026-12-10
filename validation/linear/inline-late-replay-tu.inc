static inline int tu_hook(int x);

static inline int leaf(int x)
{
	return tu_hook(x) + 1;
}

static inline int caller(int x)
{
	int (*volatile p)(int) = &leaf;

	return p(x);
}

static inline int rec(int x)
{
	return x > 0 ? rec(x - 1) + 1 : tu_hook(x);
}

static inline int pure_leaf(int x)
{
	return x + 7;
}

static inline int pure_caller(int x)
{
	int (*volatile p)(int) = &pure_leaf;

	return p(x);
}
