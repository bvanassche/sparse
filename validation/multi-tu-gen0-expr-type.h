struct g0_et;
extern struct g0_et *g0_et_p;

static inline int g0_et_same(void)
{
	return __builtin_types_compatible_p(typeof(*g0_et_p), typeof(*g0_et_p));
}

static inline int g0_et_struct(void)
{
	return __builtin_types_compatible_p(typeof(*g0_et_p), struct g0_et);
}

static inline int g0_et_member(void)
{
	return __builtin_types_compatible_p(typeof(g0_et_p->x), int);
}
