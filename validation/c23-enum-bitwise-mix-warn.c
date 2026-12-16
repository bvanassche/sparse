/*
 * Error-free companion to c23-enum-bitwise-mix-post.c: verify that mixed
 * bitwise/plain enums with post-brace or forward __bitwise widen to plain
 * int without propagating MOD_BITWISE onto declarators, while -Wbitwise
 * warnings remain active (no earlier errors).
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise be32;

enum E1 : int { E1_A = (__force be32)1, E1_B = 2 } __bitwise;
enum __bitwise E2;
enum E2 { E2_A = (__force be32)1, E2_B = 2 };

static void use_mixed_enums(void)
{
	enum E1 x1 = E1_B;
	enum E2 x2 = E2_B;
	int i1 = x1;
	int i2 = x2;

	/* Positive control: -Wbitwise must still be active. */
	be32 z = 1;
	(void)i1;
	(void)i2;
	(void)z;
}

/*
 * check-name: c23-enum-bitwise-mix-warn
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
c23-enum-bitwise-mix-warn.c:11:25: warning: mixed bitwiseness
c23-enum-bitwise-mix-warn.c:13:42: warning: mixed bitwiseness
c23-enum-bitwise-mix-warn.c:23:18: warning: incorrect type in initializer (different base types)
c23-enum-bitwise-mix-warn.c:23:18:    expected restricted be32 [usertype] z
c23-enum-bitwise-mix-warn.c:23:18:    got int
 * check-error-end
 */
