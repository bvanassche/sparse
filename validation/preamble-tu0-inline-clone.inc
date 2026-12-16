#define __bitwise __attribute__((bitwise))
struct sf_e2;
struct box_e2 {
	typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf_e2, designated_init),
		(long)0, (int)0)) v;
};
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf_e2, designated_init),
	(unsigned long)0, (unsigned int)0)) __bitwise bw_e2;
static inline int pre_inline_box(void)
{
	struct box_e2 b = { 0 };
	bw_e2 x = 0;

	return (int)b.v + (x != 0);
}
int pre_noninline(void)
{
	return pre_inline_box();
}
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf_e2, designated_init),
	(long)0, (int)0)) td_e2;
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf_e2, designated_init),
	(long)0, (int)0)) td_e2;
