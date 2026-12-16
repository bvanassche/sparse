/*
 * GNU case ranges with a single-sided fouled restricted endpoint must warn.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned short __bitwise be16;

int test_fouled_switch_range(be16 a)
{
	switch (a) {
	case ~((be16)0) ... 0:
		return 1;
	default:
		return 0;
	}
}

/*
 * check-name: bitwise-fouled-switch-range
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-fouled-switch-range.c:10:14: warning: restricted be16 degrades to integer
bitwise-fouled-switch-range.c:9:17: warning: restricted be16 degrades to integer
 * check-error-end
 */
