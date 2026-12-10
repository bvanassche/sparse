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
