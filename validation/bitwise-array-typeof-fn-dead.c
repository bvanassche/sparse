/*
 * typeof(type-name) wrapping a function type whose return or parameter type
 * contains a sized array (or struct with a sized array) must be deferred
 * through evaluation so dead if (0) branches suppress bitwise array-bound
 * warnings while live branches still warn.
 */
typedef unsigned int __attribute__((bitwise)) be32;
enum { CE = ((__attribute__((force)) be32)4) };

static void test_dead_and_live(be32 b32)
{
	if (0) {
		typeof(struct S1 { int a[CE]; } (void)) *f1 = (void *)0;
		typeof(struct S2 { int a[b32]; } (void)) *f2 = (void *)0;
		typedef typeof(struct S4 { int a[CE]; } (void)) fn4_t;
		(void)f1;
		(void)f2;
	}
	typeof(struct S5 { int a[CE]; } (void)) *f5 = (void *)0;
	(void)sizeof(f5);
	(void)sizeof(*f5);
}

/*
 * check-name: bitwise-array-typeof-fn-dead
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-vla -Wno-decl $file
 *
 * check-error-start
bitwise-array-typeof-fn-dead.c:19:34: warning: restricted be32 degrades to integer
 * check-error-end
 */
