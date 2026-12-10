static inline int helper_fwd(void)
{
	return sizeof(&h_fwd_bad_in_tu2) ? 4 : 4;
}

static inline int h_fwd_bad_in_tu2(void)
{
	return 1;
}

static inline int helper_rev(void)
{
	return 4;
}

int (*tu1_fwd_fn(void))(void) { return outer_fwd; }
int tu1_fwd_sz(void) { return (int)sizeof(struct S_vla_fwd); }
int (*tu1_rev_fn(void))(void) { return outer_rev; }
int tu1_rev_sz(void) { return (int)sizeof(struct S_vla_rev); }
