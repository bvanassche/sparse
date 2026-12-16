/*
 * Single-sided fouled restricted ordered comparisons must warn uniformly with
 * equality comparisons.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;

int test_fouled_order(be16 a)
{
	int r = 0;

	r += (~a) < (be16)0;
	r += (be16)0 <= (~a);
	r += (~a) > 0;
	r += 0 >= (~a);
	r += (~a) < ~0;
	return r;
}

/*
 * check-name: bitwise-fouled-order
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-order.c:12:15: warning: restricted be16 degrades to integer
bitwise-fouled-order.c:12:22: warning: restricted be16 degrades to integer
bitwise-fouled-order.c:13:15: warning: restricted be16 degrades to integer
bitwise-fouled-order.c:13:26: warning: restricted be16 degrades to integer
bitwise-fouled-order.c:14:15: warning: restricted be16 degrades to integer
bitwise-fouled-order.c:15:20: warning: restricted be16 degrades to integer
bitwise-fouled-order.c:16:15: warning: restricted be16 degrades to integer
 * check-error-end
 */
