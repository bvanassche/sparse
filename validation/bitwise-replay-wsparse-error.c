#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

typedef typeof((be32)0 == 1) dead_t;

static void f(int c)
{
	if (0) {
		dead_t x = 0;
		(void)x;
	}
	if (c) {
		dead_t y = 0;
		(void)y;
	}
}

/*
 * check-name: bitwise-replay-wsparse-error
 * check-command: sparse -Wbitwise -Wsparse-error -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
bitwise-replay-wsparse-error.c:4:17: error: restricted be32 degrades to integer
 * check-error-end
 */
