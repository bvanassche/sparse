enum G : unsigned char;

typedef short __attribute__((aligned(16))) s16_t;
typedef long long __attribute__((aligned(16))) l16_t;
typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
				     *(l16_t *)0,
				     *(s16_t *)0)) t_t;

t_t g_obj = 1;

static inline int blk_plain_short(int local_y)
{
	extern typeof((void)sizeof(local_y), (short)0) g_obj;
	return _Alignof(g_obj);
}

static inline int blk_dep_plain_short(int local_y)
{
	extern typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
					    (long long)0,
					    ((void)sizeof(local_y), (short)0))) g_obj;
	return _Alignof(g_obj);
}
