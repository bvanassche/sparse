struct sf4;

typedef typeof(__builtin_choose_expr(
	!__builtin_has_attribute(struct sf4, address_space),
	(unsigned short)0, 0ULL)) r4_t;
typedef r4_t __attribute__((bitwise)) bw4_t;
struct box4 {
	r4_t v;
};
typedef r4_t arr4_t[2];

enum {
	E4_SZ = sizeof(bw4_t),
};

struct bf4 {
	unsigned int f : sizeof(bw4_t);
};

typedef unsigned _BitInt(sizeof(bw4_t) * 8) bi4_t;

static int desig4[16] = {
	[sizeof(bw4_t)] = 1,
};

extern void ctx4(void) __attribute__((context(sizeof(bw4_t), sizeof(bw4_t))));

_Alignas(bw4_t) static int a4_bw;
_Alignas(struct box4) static int a4_box;
_Alignas(sizeof(bw4_t)) static int a4_sz;
