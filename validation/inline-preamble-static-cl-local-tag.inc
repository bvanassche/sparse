struct sf;

static inline int check_pinned_typeof_struct(int sub)
{
	struct local_s {
		typeof(__builtin_choose_expr(__builtin_has_attribute(struct sf, address_space), 0, (short)0)) f;
	};
	struct local_s x = { 1 };
	(void)&(static struct local_s){ 1 };
	return (int)sizeof(x.f) - sub ? 100 / ((int)sizeof(x.f) - sub) : 0;
}

static inline int check_same_tu_compat(void)
{
	struct local_p {
		typeof(__builtin_choose_expr(__builtin_has_attribute(struct sf, address_space), 0, (short)0)) f;
	};
	struct local_p a = { 1 };
	return &a == &(static struct local_p){ 1 };
}
