/*
 * Examining a function typedef in a dead branch marks SYM_FN->examined = 1
 * while suppressing parameter typeof warnings. A subsequent live
 * sizeof(F *) must still replay those suppressed warnings without warning on
 * function types that remain dead.
 */
#define __bitwise __attribute__((bitwise))

typedef unsigned int __bitwise bw_t;

struct S {
	unsigned b : 3;
};

struct S gs;

typedef void F_bw(typeof((bw_t)1));
typedef void F_bf(typeof(gs.b));
typedef typeof(gs.b) bf_td;
typedef void F_bf_td(bf_td);
typedef void F_inner(typeof((bw_t)3));
typedef void F_outer(F_inner *);
typedef void F_dead(typeof((bw_t)4));

void test(void)
{
	if (0) {
		(void)sizeof(F_bw);
		(void)sizeof(F_bf);
		(void)sizeof(F_bf_td);
		(void)sizeof(F_inner);
		(void)sizeof(F_outer);
		(void)sizeof(F_dead);
		(void)sizeof(F_dead *);
	}
	(void)sizeof(F_bw *);
	(void)sizeof(F_bf *);
	(void)sizeof(F_bf_td *);
	(void)sizeof(F_outer *);
}

/*
 * check-name: typeof-fn-param-dead-then-ptr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-fn-param-dead-then-ptr.c:17:27: warning: cast to restricted bw_t
typeof-fn-param-dead-then-ptr.c:12:20: warning: typeof applied to bitfield type
typeof-fn-param-dead-then-ptr.c:12:20: warning: typeof applied to bitfield type
typeof-fn-param-dead-then-ptr.c:21:30: warning: cast to restricted bw_t
 * check-error-end
 */
