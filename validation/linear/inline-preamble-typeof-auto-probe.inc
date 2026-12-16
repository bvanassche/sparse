struct sf;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(long long)0, (short)0)) td_t;

static inline int f_typeof_scalar(void)
{
	auto v = (typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(long long)0, (short)0)))0;
	_Static_assert(sizeof(v) > 0, "v");
	return sizeof(v);
}

static inline int f_td_scalar(void)
{
	auto v = (td_t)0;
	_Static_assert(sizeof(v) > 0, "vt");
	return sizeof(v);
}

static inline int f_cl_ptr(void)
{
	auto p = &(typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(long long)0, (short)0))){ 0 };
	_Static_assert(sizeof(p) > 0, "pcl");
	return sizeof(*p);
}

static inline int f_td_cl_ptr(void)
{
	auto p = &(td_t){ 0 };
	_Static_assert(sizeof(p) > 0, "ptcl");
	return sizeof(*p);
}

static inline int f_const_typeof_scalar(void)
{
	auto v = (const typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(long long)0, (short)0)))0;
	_Static_assert(sizeof(v) > 0, "cv");
	return sizeof(v);
}

static inline int f_chain_auto(void)
{
	auto u = (td_t)0;
	auto v = u + 1;
	_Static_assert(sizeof(v) > 0, "chain");
	return sizeof(v);
}

static inline int f_constexpr_auto(void)
{
	constexpr auto c = (td_t)0;
	_Static_assert(c == 0, "ce");
	return sizeof(c);
}

static inline int f_stmt_expr_ptr(void)
{
	int a = sizeof(*({ auto p = &(typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(long long)0, (short)0))){ 0 }; p; }));
	(void)a;
	auto q = &(typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		(long long)0, (short)0))){ 0 };
	return sizeof(*q);
}
