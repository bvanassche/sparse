struct sf;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf, address_space),
	0ULL, (unsigned short)0)) pre_raw_t;

static inline int f_addr_bw(void)
{
	typedef typeof(__builtin_choose_expr(
		!__builtin_has_attribute(struct sf, address_space),
		0ULL, (unsigned short)0)) raw_t;
	typedef raw_t __attribute__((bitwise)) lbw_t;
	lbw_t a = (__attribute__((force)) lbw_t)1;
	lbw_t b = (__attribute__((force)) lbw_t)2;

	return ~a == ~b;
}

static inline int f_inner_bw(void)
{
	typedef typeof(__builtin_choose_expr(
		!__builtin_has_attribute(struct sf, address_space),
		0ULL, (unsigned short)0)) raw_t;
	typedef raw_t __attribute__((bitwise)) lbw_t;
	lbw_t a = (__attribute__((force)) lbw_t)1;
	lbw_t b = (__attribute__((force)) lbw_t)2;

	return ~a == ~b;
}

static inline int f_outer_bw(void)
{
	return f_inner_bw();
}

static inline int f_td_bw(void)
{
	typedef pre_raw_t __attribute__((bitwise)) lbw_t;
	lbw_t a = (__attribute__((force)) lbw_t)1;
	lbw_t b = (__attribute__((force)) lbw_t)2;

	return ~a == ~b;
}
