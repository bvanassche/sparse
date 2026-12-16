#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct Bad {
	int ok;
};

struct S {
	typeof((be32)0 == 1) x;
};

static int trigger_dead(struct Bad *p)
{
	if (0)
		return sizeof(int [sizeof(struct S) + p->missing]);
	return 0;
}

static void f1_prior_error(void)
{
	(void)+(void *)0;
	{
		struct S s1;
		(void)s1;
	}
}

static void f2_clean(void)
{
	struct S s2;
	(void)s2;
}

/*
 * check-name: bitwise-replay-blocked-keep
 * check-command: sparse -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-replay-blocked-keep.c:15:56: error: no member 'missing' in struct Bad
bitwise-replay-blocked-keep.c:15:53: error: bad constant expression type
bitwise-replay-blocked-keep.c:15:24: error: cast from unknown type
bitwise-replay-blocked-keep.c:15:24: error: cannot size expression
bitwise-replay-blocked-keep.c:21:15: error: incompatible type for operation (+):
bitwise-replay-blocked-keep.c:21:15:    void *
bitwise-replay-blocked-keep.c:9:17: warning: restricted be32 degrades to integer
 * check-error-end
 */
