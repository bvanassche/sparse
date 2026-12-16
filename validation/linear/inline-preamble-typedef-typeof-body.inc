struct sf;

typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0LL, (short)0)) td_sz_t;

static inline int f_td(void)
{
	td_sz_t x = 0;

	return sizeof(x);
}

static inline int f_td_auto(void)
{
	auto x = (td_sz_t)0;

	return sizeof(x);
}
