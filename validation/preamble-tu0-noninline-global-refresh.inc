#define __bitwise __attribute__((bitwise))
struct sf;
struct other;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(long)0, (int)0)) __bitwise bw_t;

bw_t id_bw(bw_t x)
{
	return x;
}

bw_t fwd_bw(bw_t x);
bw_t fwd_bw(bw_t x)
{
	return x;
}

bw_t g_bw = 0;
bw_t g_tent;
static bw_t g_stat = 0;

static bw_t helper_bw(bw_t x)
{
	return x;
}

static inline bw_t wrap_helper_bw(bw_t x)
{
	return helper_bw(x);
}
