static int tu_hook(int x);

static inline int (*get_tu_hook(void))(int)
{
	return tu_hook;
}

static inline int hook_leaf(int x)
{
	return get_tu_hook()(x) + 1;
}

static int (*pre_get(void))(int)
{
	return hook_leaf;
}
