struct sf;

static inline int get_sz_typeof(void)
{
	return sizeof((static typeof(__builtin_choose_expr(__builtin_has_attribute(struct sf, address_space), 0, (short)0))){ 42 });
}

static inline int get_sz_typeof_unqual(void)
{
	return sizeof((static typeof_unqual(const __typeof__(__builtin_choose_expr(__builtin_has_attribute(struct sf, address_space), 0LL, (short)0)))){ 42 });
}

static int (*pre_take)(void) = get_sz_typeof;
_Static_assert(__builtin_constant_p(get_sz_typeof_unqual()) == 0, "pre unqual");
