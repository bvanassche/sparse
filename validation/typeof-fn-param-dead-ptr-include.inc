#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise bw_t;

struct S {
	unsigned b : 3;
};

extern struct S gs;

typedef void F_bw(typeof((bw_t)1));
typedef void F_bf(typeof(gs.b));
typedef typeof(gs.b) bf_td;
typedef void F_bf_td(bf_td);
typedef void (*F_ret(void))(typeof((bw_t)2));
