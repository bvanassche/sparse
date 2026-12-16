/*
 * 1. Intermediate live sizeof(FP *) must not clear SYM_FN->suppressed_type_warn
 *    while the function's return type still carries suppressed warnings.
 * 2. Dead-only sizeof(F_dead *) (without sizeof(F_dead)) must not leak
 *    warnings at end-of-TU deferred typeof checks.
 */
#define __bitwise __attribute__((bitwise))
#define __force __attribute__((force))
typedef unsigned int __bitwise bw_t;

struct S {
	unsigned b : 3;
};
extern struct S gs;

typedef struct {
	int a[(__force bw_t)4];
} F_arr(typeof(1) __bitwise);
typedef F_arr *FP_arr;

typedef struct {
	typeof(gs.b) x;
} F_bf(typeof(1) __bitwise);
typedef F_bf *FP_bf;

typedef void F_dead_file(typeof((bw_t)1));

void test(void)
{
	if (0) {
		typedef void F_dead_block(typeof((bw_t)2));
		(void)sizeof(F_dead_block *);
		(void)sizeof(F_dead_file *);
		(void)sizeof(F_arr);
		(void)sizeof(F_bf);
	}
	(void)sizeof(FP_arr *);
	(void)sizeof(F_arr);
	(void)sizeof(FP_bf *);
	(void)sizeof(F_bf);
}

/*
 * check-name: typeof-fn-ret-and-dead-ptr
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-fn-ret-and-dead-ptr.c:17:16: warning: restricted bw_t degrades to integer
typeof-fn-ret-and-dead-ptr.c:12:20: warning: typeof applied to bitfield type
 * check-error-end
 */
