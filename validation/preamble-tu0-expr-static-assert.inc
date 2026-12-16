#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

struct sf;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	0ULL, (unsigned short)0)) __bitwise bw_t;

struct box {
	typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf, packed),
		0LL, (short)0)) x;
};

_Static_assert(sizeof(bw_t) == 2, "tu0 bw_t");
_Static_assert(sizeof(struct box) == 2, "tu0 box");

int use_tu0(void)
{
	return (int)sizeof(bw_t) + (int)sizeof(struct box) +
	       (int)__builtin_offsetof(struct box, x) +
	       (int)(__force unsigned short)(bw_t)0;
}
