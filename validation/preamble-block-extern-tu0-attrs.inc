enum G : unsigned char;

typedef const short __attribute__((aligned(16))) cs16_t;
typedef const long long __attribute__((aligned(16))) cl16_t;
typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16,
				     *(cl16_t *)0,
				     *(cs16_t *)0)) t_t;

t_t g_obj = 1;

static inline int use_obj(int local_y)
{
	extern typeof(__builtin_choose_expr(sizeof(local_y) > 0,
					    *(t_t *)0,
					    *(t_t *)0)) g_obj;
	return _Alignof(g_obj);
}
