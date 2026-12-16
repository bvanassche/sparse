/*
 * Non-fouled bitwise pointers must accept fouled bitwise value arguments in
 * non-arithmetic atomic/sync builtins without warnings, while rejecting plain
 * integer value arguments with -Wbitwise warnings (no earlier errors to mask
 * warnings via has_error).
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;

int test_atomic_fouled_valid(be16 *bp, be16 b)
{
	int r = 0;

	r += __sync_bool_compare_and_swap(bp, ~b, b);
	__atomic_store_n(bp, ~b, 0);
	(void)__atomic_fetch_and(bp, ~b, 0);

	/* Positive control: plain integer arguments must still warn. */
	r += __sync_bool_compare_and_swap(bp, 1, 2);
	return r;
}

/*
 * check-name: bitwise-atomic-fouled-valid
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-atomic-fouled-valid.c:19:47: warning: incorrect type in argument 2 (different base types)
bitwise-atomic-fouled-valid.c:19:47:    expected restricted be16
bitwise-atomic-fouled-valid.c:19:47:    got int
bitwise-atomic-fouled-valid.c:19:50: warning: incorrect type in argument 3 (different base types)
bitwise-atomic-fouled-valid.c:19:50:    expected restricted be16
bitwise-atomic-fouled-valid.c:19:50:    got int
 * check-error-end
 */
