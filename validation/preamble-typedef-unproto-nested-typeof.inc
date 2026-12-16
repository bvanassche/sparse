enum G : unsigned char;

typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16, 0LL, (short)0))
	(*outer_fn_t)(void (*cb)(int));
typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16, 0LL, (short)0))
	(*outer_fn_t)(void (*cb)());
