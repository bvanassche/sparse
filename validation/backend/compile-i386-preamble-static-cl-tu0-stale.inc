struct sf;

struct s_cl {
	int x;
};

static inline int *get_sz(void)
{
	return &(static int){ sizeof(typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(int)0, (char)0))) };
}

static inline long long *get_s_cl(void)
{
	return &(static long long){ sizeof(typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(long long)0, (short)0))) };
}

static inline struct s_cl *get_agg_cl(void)
{
	return &(static struct s_cl){
		.x = sizeof(typeof(__builtin_choose_expr(
			__builtin_has_attribute(struct sf, packed),
			(int)0, (char)0)))
	};
}

int tu0_fn(void)
{
	return *get_sz() + (int)*get_s_cl() + get_agg_cl()->x;
}

static int *(*pre_take)(void) = get_sz;
