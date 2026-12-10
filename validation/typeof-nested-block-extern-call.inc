static inline void vf_pre(void)
{
}
static inline int if_pre(void)
{
	return 0;
}

static inline void pre_call_helper(void)
{
	typeof(typeof(vf_pre)) mix_call;
	mix_call();
}

static inline void pre_unused_helper(void)
{
	typeof(typeof(vf_pre)) mix_unused;
	mix_unused();
}

static inline void pre_nonfn_helper(void)
{
	typeof(typeof(if_pre())) non_fn_sym;
	(void)non_fn_sym;
}
