#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct fwd_attr {
	int a;
};

static inline typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct fwd_attr, designated_init),
	(be32)0, (int)0)) h_ret(void)
{
	return (int)1;
}
