#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

enum G : unsigned char;
typedef typeof(__builtin_choose_expr(_Alignof(enum G) == 16, 0ULL,
	(unsigned short)0)) __bitwise bw_t;

enum E {
	A = (__force bw_t)0,
};

static bw_t g_val = A;
