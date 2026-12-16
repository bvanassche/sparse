static inline int *get_shared_cl(void)
{
	return &(static int){ 42 };
}

int *pre_use(void)
{
	return get_shared_cl();
}
