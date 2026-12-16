#define __bitwise __attribute__((bitwise))

struct sf;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0ULL, (unsigned short)0)) __bitwise bw_t;

bw_t f_pub(bw_t x);

bw_t noninl_f(bw_t x)
{
	return f_pub(x);
}

bw_t f_pub(bw_t x)
{
	return x;
}

bw_t g_pub = 0;
extern bw_t g_pub;
bw_t g_ctrl = 0;
