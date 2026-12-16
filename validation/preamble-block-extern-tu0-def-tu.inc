enum G : unsigned char;

typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16, 0LL, (short)0)) t_t;

t_t g_obj = 1;

static inline void h_ext(int local_x, int local_y)
{
	extern typeof(local_x) g_ext(t_t);
	extern typeof((void)sizeof(local_y), (t_t)0) g_obj __attribute__((aligned(32)));

	(void)g_ext(0);
	(void)g_obj;
}
