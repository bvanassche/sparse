static inline void vf_inl(void)
{
}

static inline void pre_blk_fn_ok(void)
{
	typeof(typeof(vf_inl)) cb_pre_ok;
	cb_pre_ok();
}

static inline void pre_blk_fn_leak(void)
{
	typeof(typeof(vf_inl)) cb_pre_leak;
	cb_pre_leak();
}
