enum ef : unsigned char;
struct box { char c; enum ef e; };

static inline int h_init(void)
{
	return 2;
}

static inline int h_bad_in_tu2(void);

static inline int outer(void)
{
	struct ls;
	typedef struct ls arr_t[sizeof(&h_init) ? 2 : 1];
	enum { K = __builtin_has_attribute(arr_t, packed) };
	struct ls {
		typeof(_Generic((typeof(__builtin_choose_expr(sizeof(struct box) == 32, 0, (short)0)))0,
				int: (char)0,
				default: &h_bad_in_tu2)) b;
	};
	arr_t x;
	return (int)sizeof(x) + K;
}
