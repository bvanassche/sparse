#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise be32;

struct S3 {
	typeof(*((be32)0 + 1 ? (void (*)(void))0 : (void (*)(void))0)) * __attribute__((noreturn)) fp;
};

struct S_dead_only {
	typeof(*((be32)0 + 1 ? (void (*)(void))0 : (void (*)(void))0)) * __attribute__((noreturn)) fp;
};

struct S_cycle {
	struct S_cycle *next;
	typeof(*((be32)0 + 1 ? (void (*)(void))0 : (void (*)(void))0)) * __attribute__((noreturn)) fp;
};

static void f(int c)
{
	if (0) {
		(void)sizeof(struct S3);
		(void)sizeof(struct S_dead_only);
		(void)sizeof(struct S_cycle);
	}
	if (c) {
		struct S3 s3;
		struct S_cycle cyc;

		(void)s3;
		(void)cyc;
	}
}

/*
 * check-name: bitwise-replay-ptr-typeof
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-replay-ptr-typeof.c:5:19: warning: restricted be32 degrades to integer
bitwise-replay-ptr-typeof.c:14:19: warning: restricted be32 degrades to integer
 * check-error-end
 */
