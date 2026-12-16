#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

static constexpr be32 CE = (__force be32)4;

static int f(void)
{
	if (0)
		(void)sizeof(int[CE]);
	return (int)sizeof(int[CE]);
}

/*
 * check-name: bitwise-array-dead-sizeof-vla
 * check-command: sparse -std=gnu23 -Wbitwise -Wvla -Wno-decl $file
 *
 * check-error-start
bitwise-array-dead-sizeof-vla.c:11:32: warning: restricted be32 degrades to integer
 * check-error-end
 */
