static int ps_hook(void);
static int ps_cnt;
static int ps_leaf(void)
{
	if (ps_cnt > 10)
		goto out;
	ps_cnt++;
out:
	return ps_cnt;
}
static int ps_fn(void)
{
	return ps_hook() + ps_leaf();
}
static inline int ps_inl(void)
{
	return ps_fn() + 1;
}
static inline int ps_reinl(void)
{
	return ps_hook() + 3;
}
