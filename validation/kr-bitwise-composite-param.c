#define __bitwise __attribute__((bitwise))
typedef unsigned int u32;
typedef unsigned int __bitwise __be32;

void k3(int (*p)());
void k3(p) int (*p)(__be32); { (void)p; }

static int takes_u32(u32 x) { return (int)x; }
static int takes_be32(__be32 x) { (void)x; return 0; }

static void test(void)
{
	typeof(&k3) fp = k3;

	k3(takes_u32);
	fp(takes_u32);
	fp(takes_be32);
}

/*
 * check-name: kr-bitwise-composite-param
 * check-command: sparse -std=gnu17 -Wbitwise -Wno-decl -Wno-old-style-definition $file
 *
 * check-error-start
kr-bitwise-composite-param.c:15:12: warning: incorrect type in argument 1 (incompatible argument 1 (different base types))
kr-bitwise-composite-param.c:15:12:    expected int ( *p )( ... )
kr-bitwise-composite-param.c:15:12:    got int ( * )( ... )
kr-bitwise-composite-param.c:16:12: warning: incorrect type in argument 1 (incompatible argument 1 (different base types))
kr-bitwise-composite-param.c:16:12:    expected int ( *p )( ... )
kr-bitwise-composite-param.c:16:12:    got int ( * )( ... )
 * check-error-end
 */
