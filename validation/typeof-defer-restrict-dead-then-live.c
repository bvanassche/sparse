/*
 * A deferred typeof() bitwise typedef over a bitfield first touched inside a
 * dead if(0) arm must still replay its suppressed "typeof applied to bitfield
 * type" warning when later used in a live sizeof(bw_bf *).
 */
#define __bitwise __attribute__((bitwise))

struct S {
	int b : 3;
};

void test_bf_dead_then_live(struct S s)
{
	typedef typeof(s.b) __bitwise bw_bf;

	if (0)
		(void)sizeof(bw_bf *);
	(void)sizeof(bw_bf *);
}

/*
 * check-name: typeof-defer-restrict-dead-then-live
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-defer-restrict-dead-then-live.c:9:15: warning: typeof applied to bitfield type
 * check-error-end
 */
