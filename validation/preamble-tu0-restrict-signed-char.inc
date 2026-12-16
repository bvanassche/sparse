#define __bitwise __attribute__((bitwise))
struct sf;

typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(long)0, (int)0)) __bitwise bw_ctrl;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(signed int)0, (int)0)) __bitwise bw_int;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(unsigned char)0, (char)0)) __bitwise bw_uch;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf, packed),
	(signed char)0, (char)0)) __bitwise bw_sch;

bw_ctrl g_ctrl;
bw_int g_int;
bw_uch g_uch;
bw_sch g_sch;
