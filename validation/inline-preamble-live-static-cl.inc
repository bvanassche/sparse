static inline int *pre_live_static_cl(void)
{
	return &(static int){ 10 };
}

static inline int *pre_live_static_cl_nested(void)
{
	struct inner_s { int v; };
	return &(static struct inner_s){ 20 }.v;
}

static inline int *pre_live_auto_vs_static(void)
{
	return pre_live_static_cl();
}

static int *(*pre_take)(void) = pre_live_static_cl;
static int pre_sz = sizeof(*pre_live_static_cl());
