#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

static inline int read_constexpr(void)
{
	constexpr be32 k = (__force be32)4;

	return (__force int)k;
}
