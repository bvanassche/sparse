/*
 * typeof(int[b32]) must defer array examination until evaluation so live
 * sizeof(typeof(int[b32])) warns once and dead if (0) branches stay quiet.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))

typedef unsigned int __bitwise be32;
enum { CE = (__force be32)4 };

void test_typeof_arr_dead(be32 b32)
{
	(void)sizeof(typeof(int[b32]));
	if (0) {
		(void)sizeof(typeof(int[b32]));
		typeof(int[CE]) dead_arr;
		typeof(int[b32]) *dead_ptr = (void *)0;
		(void)dead_arr;
		(void)dead_ptr;
	}
}

/*
 * check-name: bitwise-array-typeof-dead
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-array-typeof-dead.c:13:15: warning: cast from restricted be32
 * check-error-end
 */
