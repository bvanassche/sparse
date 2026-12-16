enum G : unsigned char;

typedef void cb_t(typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
					       (long long *)0,
					       (short *)0)));
typedef void cb_t();
