struct sf;

static inline int check_bw_typeof(int x)
{
	typedef typeof(__builtin_choose_expr(__builtin_has_attribute(struct sf, address_space), 0U, (unsigned short)0)) __attribute__((bitwise)) local_bw_t;
	struct W {
		const local_bw_t *p;
	};
	struct W w = {
		.p = &((static local_bw_t){ (__attribute__((force)) local_bw_t)1 })
	};
	const local_bw_t *q =
		&((static local_bw_t){ (__attribute__((force)) local_bw_t)2 });
	return (w.p != q) + ((int)sizeof(*w.p) == x);
}

static inline int check_bw_nested_cl(void)
{
	typedef typeof(0) __attribute__((bitwise)) local_bw_t;
	struct W {
		const local_bw_t *p;
	};
	auto arr = (struct W[]){
		{ .p = &((static local_bw_t){ (__attribute__((force)) local_bw_t)1 }) }
	};
	_Static_assert(sizeof(arr) > 0, "arr");
	return arr[0].p != (const local_bw_t *)0;
}
