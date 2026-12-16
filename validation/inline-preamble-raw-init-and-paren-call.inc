#define __bitwise __attribute__((bitwise))

struct sf;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0ULL, (unsigned short)0)) __bitwise bw_t;

enum E11 : int;

static inline int fn_e11_raw(void)
{
	static int s = (int)(enum E11)1;

	return s;
}

static inline int helper_sz(void)
{
	return (int)sizeof(bw_t);
}

static inline int call_paren(void)
{
	return (&helper_sz)();
}
