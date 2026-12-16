#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

struct sf12;

static inline int fn12_sz(void)
{
	typedef typeof(__builtin_choose_expr(
		__builtin_has_attribute(struct sf12, address_space),
		0ULL, 0U)) __bitwise lbw_t;
	constexpr lbw_t c = (__force lbw_t)1;
	lbw_t x = 0;

	_Static_assert(sizeof(x) > 0 && sizeof(lbw_t) > 0, "lbw");
	_Static_assert((c & (__force lbw_t)1) == (__force lbw_t)1, "eq");
	return sizeof(x);
}

static inline int fn12_param(be32 a, int b)
{
	_Static_assert(sizeof((typeof(a)){ 0 }) == sizeof(be32), "be32");
	_Static_assert(sizeof(*(typeof(b) *)0) == sizeof(int), "int");
	(void)b;
	return a == 0;
}
