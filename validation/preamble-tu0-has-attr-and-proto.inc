struct sf2;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf2, address_space),
	0ULL, (unsigned short)0)) raw2_t;

struct box2_attr {
	raw2_t m;
};

struct box2_kr {
	raw2_t m;
};

struct box2_kr tu0_kr_fn(int x);
struct box2_kr tu0_kr_fn(x)
	int x;
{
	struct box2_kr b = { (unsigned short)x };

	return b;
}

struct box2_tp {
	raw2_t m;
};

extern struct box2_tp tu0_tp_g;
typeof(tu0_tp_g) tu0_tp_g = { 0 };
