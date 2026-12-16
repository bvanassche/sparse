struct sf8;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf8, address_space),
	0, (struct { int a[4]; }){ 0 })) sf8_t;

static inline int f_cl_local(void)
{
	static sf8_t sl;

	return (int)sizeof((static typeof(sl)){ 0 });
}
