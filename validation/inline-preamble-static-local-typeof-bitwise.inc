struct sf;

static inline int two_step_bw_with_static_raw(int expected_sz)
{
	typedef typeof(__builtin_choose_expr(
		!__builtin_has_attribute(struct sf, address_space),
		0ULL, (unsigned short)0)) raw_t;
	typedef raw_t __attribute__((bitwise)) lbw_t;
	static raw_t s_raw;
	static lbw_t s_lbw;
	static raw_t *p_raw = &s_raw;
	static int sz = (int)sizeof(raw_t);
	lbw_t a = (__attribute__((force)) lbw_t)1;
	lbw_t b = (__attribute__((force)) lbw_t)2;

	(void)p_raw;
	(void)sz;
	return (~a == ~b) + (int)(a == s_lbw) + ((int)sizeof(s_raw) == expected_sz);
}

static inline void *named_static_local_addr(void)
{
	typedef unsigned int __attribute__((bitwise)) nbe32;
	static typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, address_space),
		(nbe32)0, (int)0)) s_named;
	static void *p_named = &s_named;

	s_named = 1;
	return p_named;
}
