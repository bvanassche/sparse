static inline int leaf(void)
{
	return 42;
}

static int (*pre_get(void))(void)
{
	return leaf;
}

static inline int (*get_leaf(void))(void)
{
	return leaf;
}

static int tu_hook(int x);

static inline int hook_leaf(int x)
{
	return tu_hook(x) + 1;
}

static int (*pre_get_hook(void))(int)
{
	return hook_leaf;
}
