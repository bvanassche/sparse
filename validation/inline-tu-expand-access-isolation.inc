static inline int h_fwd_bad_in_tu2(void);
static inline int helper_fwd(void);

static inline int outer_fwd(void)
{
	return (int)sizeof(char[helper_fwd()]);
}

struct S_vla_fwd {
	typeof(sizeof(char[helper_fwd()])) x;
};

static inline int h_rev_bad_in_tu2(void);
static inline int helper_rev(void);

static inline int outer_rev(void)
{
	return (int)sizeof(char[helper_rev()]);
}

struct S_vla_rev {
	typeof(sizeof(char[helper_rev()])) x;
};
