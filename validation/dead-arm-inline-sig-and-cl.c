/*
 * Calling an inline function only inside dead if(0) or switch(0) arms must
 * suppress both replayed signature warnings and re-evaluated compound-literal
 * initializer warnings during inline_function().
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise bw_t;

static inline typeof(((__force bw_t)1) + 1) helper_typeof_ret(void)
{
	return 0;
}

enum ef : unsigned char;
struct box {
	char c;
	enum ef e;
};

struct dst {
	bw_t b;
};

static inline int helper_cl(void)
{
	auto r = (struct dst){
		.b = __builtin_choose_expr(sizeof(struct box) == 2,
					   (__force bw_t)0, 1)
	};
	enum { E = sizeof(r) };
	return E;
}

enum ef : unsigned char { EF0 = 1 } __attribute__((aligned(16)));

int dead_calls(void)
{
	int res = 0;

	if (0)
		res += helper_typeof_ret() + helper_cl();

	switch (0) {
	case 1:
		res += helper_typeof_ret() + helper_cl();
		break;
	}
	return res;
}

/*
 * check-name: dead-arm-inline-sig-and-cl
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 */
