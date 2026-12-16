#define __bitwise __attribute__((bitwise))

struct sf;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0ULL, (unsigned short)0)) __bitwise bw_t;

static inline int get_bw_size(void)
{
	return (int)sizeof(bw_t);
}

bw_t tu0_var = 0;
