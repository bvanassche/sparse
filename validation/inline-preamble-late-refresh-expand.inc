#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct fwd5;

static inline int callee5(typeof(((struct fwd5 *)0)->x) p, int n)
{
	if (n <= 0)
		return 0;
	{
		be32 bad = 0;

		(void)(bad + 1);
	}
	return callee5(p, n - 1);
}
