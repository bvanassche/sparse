#define __bitwise __attribute__((bitwise))
struct sf13;

typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf13, designated_init),
	(unsigned int)0, (unsigned short)0)) __bitwise tu_bw_t;

struct tu_box13 {
	typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf13, designated_init),
		(unsigned int)0, (unsigned short)0)) val;
	tu_bw_t bval;
};

extern tu_bw_t ext_bw13;

static inline tu_bw_t take_bw13(tu_bw_t v)
{
	return v;
}
