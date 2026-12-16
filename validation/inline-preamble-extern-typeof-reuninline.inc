#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct sf6a;
struct sf6b;

inline int promo6(typeof(((struct sf6a *)0)->x) p)
{
	return (int)p + 1;
}

inline int once6(typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf6b, designated_init), 0L, 0)) p)
{
	return (int)p + 2;
}
extern inline int once6(typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct sf6b, designated_init), 0L, 0)) p);
