#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct S_live {
	typeof((be32)0 == 1) x;
};

struct S_dead {
	typeof((be32)0 == 1) x;
};

static void test_live(void)
{
	int a[sizeof(struct S_live) + 0x10000000];
	(void)a;
}

static void test_dead(void)
{
	if (0) {
		struct S_dead d;
		(void)d;
	}
	int b[sizeof(struct S_dead) + 0x10000000];
	(void)b;
}

/*
 * check-name: bitwise-replay-wsparse-error-phase
 * check-command: sparse -Wbitwise -Wsparse-error -Wno-vla -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
bitwise-replay-wsparse-error-phase.c:5:17: error: restricted be32 degrades to integer
bitwise-replay-wsparse-error-phase.c:9:17: error: restricted be32 degrades to integer
 * check-error-end
 */
