struct sf;

static inline int *get_sz(void)
{
	return &(static int){ sizeof(typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(int)0, (char)0))) };
}

static int *(*pre_take)(void) = get_sz;
