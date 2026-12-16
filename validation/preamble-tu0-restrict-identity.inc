#define __bitwise __attribute__((bitwise))
struct sf;
typedef typeof(__builtin_has_attribute(struct sf, packed)) __bitwise bw_t;
extern bw_t g_bw;

static inline bw_t get_bw(void)
{
	bw_t z = 0;

	return z;
}

int use_both(void)
{
	bw_t *p = &g_bw;
	bw_t b = 0;

	(void)get_bw();
	return (*p != 0) + (get_bw() == b);
}
