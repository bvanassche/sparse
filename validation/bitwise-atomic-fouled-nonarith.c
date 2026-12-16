/*
 * Non-arithmetic atomic/sync builtins must reject pointers to fouled
 * restricted types.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;

int test_atomic_fouled(typeof(~(be16)0) *fp, be16 b)
{
	int r = 0;

	r += __sync_bool_compare_and_swap(fp, ~b, b);
	(void)__atomic_load_n(fp, 0);
	__atomic_store_n(fp, ~b, 0);
	(void)__atomic_fetch_and(fp, ~b, 0);
	return r;
}

/*
 * check-name: bitwise-atomic-fouled-nonarith
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-atomic-fouled-nonarith.c:12:43: error: invalid type for argument 1:
bitwise-atomic-fouled-nonarith.c:12:43:         fouled restricted be16 *fp
bitwise-atomic-fouled-nonarith.c:13:31: error: invalid type for argument 1:
bitwise-atomic-fouled-nonarith.c:13:31:         fouled restricted be16 *fp
bitwise-atomic-fouled-nonarith.c:14:26: error: invalid type for argument 1:
bitwise-atomic-fouled-nonarith.c:14:26:         fouled restricted be16 *fp
bitwise-atomic-fouled-nonarith.c:15:34: error: invalid type for argument 1:
bitwise-atomic-fouled-nonarith.c:15:34:         fouled restricted be16 *fp
 * check-error-end
 */
