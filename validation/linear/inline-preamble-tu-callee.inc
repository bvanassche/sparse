static int tu_hook(int x);

static inline int hook_leaf(int x)
{
	return tu_hook(x) + 1;
}

static inline int (*get_leaf(void))(int)
{
	return hook_leaf;
}

static int (*pre_get(void))(int)
{
	return hook_leaf;
}
