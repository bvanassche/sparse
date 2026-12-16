struct sf;

static inline int *get_cl_b4(void)
{
	constexpr int k = __builtin_has_attribute(struct sf, address_space) ? 4 : 1;
	return &(static int){ k };
}

static inline int *get_tls_cl_b4(void)
{
	constexpr int k = __builtin_has_attribute(struct sf, address_space) ? 8 : 2;
	return &(_Thread_local static int){ k };
}

static int *(*pre_take)(void) = get_cl_b4;
_Static_assert(__builtin_constant_p(get_tls_cl_b4()) == 0, "pre probe");
