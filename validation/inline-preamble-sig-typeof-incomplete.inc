#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct fwd2;

static inline typeof(((struct fwd2 *)0)->x) h_sig(void)
{
	return 0;
}
