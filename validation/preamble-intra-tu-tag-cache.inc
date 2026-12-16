#define __bitwise __attribute__((bitwise))

struct sf;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0ULL, (unsigned short)0)) __bitwise bw_t;

struct box {
	typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		0LL, (short)0)) x;
};
