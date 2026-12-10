static inline int *pre_get_static(void)
{
	return &(static int){ 10 };
}

static int *pre_caller(void)
{
	return pre_get_static();
}

static inline int *tu_get_static(void)
{
	return &(static int){ 20 };
}
