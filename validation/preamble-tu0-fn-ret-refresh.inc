#define __bitwise __attribute__((bitwise))
struct sf;
typedef typeof(__builtin_has_attribute(struct sf, packed)) __bitwise bw_t;

bw_t id_bw(bw_t x)
{
	return x;
}

int use_id(void)
{
	bw_t a = 0;

	return id_bw(a) == a;
}

struct sf2;
struct box {
	typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf2, designated_init),
		(long)0, (int)0)) v;
};

struct box take_box(struct box b)
{
	return b;
}
