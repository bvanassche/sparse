static inline int pre_rec_err(int n)
{
	int err = n > 0 ? pre_rec_err(n - 1) : (int)(void *)0 + (void *)0;
	int *warn_suppressed = 123;
	return err + *warn_suppressed;
}

static inline int (*get_pre_rec_err(void))(int)
{
	return pre_rec_err;
}
