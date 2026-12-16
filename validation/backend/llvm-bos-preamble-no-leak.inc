static inline int pre_dead_fn(void)
{
	return 77;
}

static inline int pre_bos_helper(void)
{
	int (*fp)(void) = pre_dead_fn;
	return fp != nullptr ? 0 : 1;
}
