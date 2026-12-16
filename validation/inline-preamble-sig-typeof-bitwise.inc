#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

struct fwd_sig;
struct fwd_stat;
struct fwd_attr { int a; };
struct fwd_wrap;

static inline void h_sig(typeof(((struct fwd_sig *)0)->x) p)
{
	(void)p;
}

static inline typeof(((struct fwd_sig *)0)->x) h_ret(void)
{
	return 0;
}

static inline int h_stat(void)
{
	static typeof(((struct fwd_stat *)0)->x) sx;
	sx = 1;
	return (__force int)sx;
}

static inline int h_has_attr(void)
{
	return __builtin_has_attribute(struct fwd_attr, designated_init);
}

static inline typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct fwd_attr, designated_init),
	(be32)0, (int)0)) h_attr_sig(void)
{
	return 0;
}

static inline void h_callee(typeof(((struct fwd_wrap *)0)->x) p)
{
	(void)p;
}

static inline void h_wrapper(int plain)
{
	if (0)
		h_callee(0);
	(void)plain;
}
