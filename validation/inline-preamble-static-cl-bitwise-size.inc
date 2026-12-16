struct sf;

static inline int get_bw_sz(void)
{
	typedef typeof(__builtin_choose_expr(__builtin_has_attribute(struct sf, address_space), 0U, (unsigned short)0)) __attribute__((bitwise)) local_bw_t;
	return (int)sizeof(*&((static local_bw_t){ (__attribute__((force)) local_bw_t)1 }));
}
