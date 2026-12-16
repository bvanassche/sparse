#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

static void test(void)
{
	be32 a = (be32)(void *)0;
	be32 b = (__force int)(void *)0;
	be32 c = (__force int)nullptr;

	(void)a;
	(void)b;
	(void)c;
}

/*
 * check-name: bitwise-null-restricted-value
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-null-restricted-value.c:7:19: warning: cast to restricted be32
bitwise-null-restricted-value.c:8:19: warning: incorrect type in initializer (different base types)
bitwise-null-restricted-value.c:8:19:    expected restricted be32 [usertype] b
bitwise-null-restricted-value.c:8:19:    got int
bitwise-null-restricted-value.c:9:19: warning: incorrect type in initializer (different base types)
bitwise-null-restricted-value.c:9:19:    expected restricted be32 [usertype] c
bitwise-null-restricted-value.c:9:19:    got int
 * check-error-end
 */
