typedef int __attribute__((bitwise)) bw_t;

struct S {
	int bf : 3;
};

struct Use {
	typeof(((struct S *)0)->bf) x;
};

static inline bw_t h(void)
{
	static bw_t x = 1;

	return x;
}

void f(void)
{
	if (0) {
		struct Use u;
		int a[__builtin_constant_p(h()) + 1];

		(void)u;
		(void)a;
	}
	struct Use v;

	(void)v;
	(void)h();
}

/*
 * check-name: dead-replay-werror-max-warnings
 * check-command: sparse -Wsparse-error -Wbitwise -fmax-warnings=0 -std=gnu23 -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
dead-replay-werror-max-warnings.c:4:16: error: typeof applied to bitfield type
dead-replay-werror-max-warnings.c:13:25: error: incorrect type in initializer (different base types)
dead-replay-werror-max-warnings.c:13:25:    expected restricted bw_t static [usertype] x
dead-replay-werror-max-warnings.c:13:25:    got int
 * check-error-end
 */
