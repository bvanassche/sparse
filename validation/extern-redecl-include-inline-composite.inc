static inline void pre_fn_param(double (*cb)(double));
static inline void pre_fn_param(double (*cb)())
{
	cb(1.0);
}

static double pre_bad_ret(int x)
{
	return x;
}

static inline double (*pre_fn_ret(void))(double);
static inline double (*pre_fn_ret(void))()
{
	return pre_bad_ret;
}
