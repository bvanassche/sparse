enum G : unsigned char;

typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
				     (long long)0, (short)0)) t_t;

t_t g_obj = 1;

static inline int bad_double_blk(int local_y)
{
	extern typeof((void)sizeof(local_y), 0.0) g_obj;
	return sizeof(g_obj);
}

static inline int bad_dep_double_blk(int local_y)
{
	extern typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
					    (short)0,
					    ((void)sizeof(local_y), 0.0))) g_obj;
	return sizeof(g_obj);
}
