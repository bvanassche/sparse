static inline int *pre_get_i(void)
{
	return &(static int){ 10 };
}

static int *pre_caller_i(void)
{
	return pre_get_i();
}

static inline int *pre_get_a(void)
{
	return (static int[2]){ 30, 40 };
}

static int *pre_caller_a(void)
{
	return pre_get_a();
}
