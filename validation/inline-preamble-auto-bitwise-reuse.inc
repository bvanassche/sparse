#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

static inline int fn18(void)
{
	typedef unsigned int __bitwise lbe_t;
	static lbe_t s = (__force lbe_t)0;

	s = (__force lbe_t)((__force int)s + 1);
	return (int)sizeof(s) + (s == (__force lbe_t)1);
}
