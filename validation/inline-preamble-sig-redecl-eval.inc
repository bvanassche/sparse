#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct sf;

static inline typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf, address_space),
	(be32)0, (int)0)) h_late(void)
{
	return 0;
}

static inline typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0LL, (short)0)) h_rec(int n)
{
	return n > 0 ? h_rec(n - 1) : 0;
}

inline typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0LL, (short)0)) c99_fn(void)
{
	return 7;
}

extern typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0LL, (short)0)) g_ext_var;

static inline int outer_ext(void)
{
	static int k_ext = (int)sizeof(g_ext_var);

	return k_ext;
}
