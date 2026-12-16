struct sf;

static inline typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0LL, (short)0)) helper(void)
{
	return 0;
}

static inline int outer_call(void)
{
	static int k_call = (int)sizeof(helper());

	return k_call;
}

static inline int outer_indirect(void)
{
	static int k_ind = (int)sizeof((&helper)());

	return k_ind;
}

static inline int outer_generic(void)
{
	static int k_gen = _Generic(helper(), long long: 8, default: 2);

	return k_gen;
}
