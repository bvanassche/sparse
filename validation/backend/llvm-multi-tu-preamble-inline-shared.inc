static inline int leaf(void)
{
	return 42;
}

static int (*pre_get(void))(void)
{
	return leaf;
}

static int (*pre_p)(void) = leaf;

static inline int (*get_leaf(void))(void)
{
	return leaf;
}

static int s;

static inline int leaf_s(void)
{
	return s;
}

static int (*pre_get_s(void))(void)
{
	return leaf_s;
}
