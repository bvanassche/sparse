static inline int pre_rec(int n)
{
	return n > 0 ? pre_rec(n - 1) : 0;
}

static inline int call_pre_rec(int n)
{
	return pre_rec(n);
}

static inline int pre_rec_err(int n)
{
	return n > 0 ? pre_rec_err(n - 1) : (int)(void *)0 + (void *)0;
}

static inline int (*get_pre_rec_err(void))(int)
{
	return pre_rec_err;
}
