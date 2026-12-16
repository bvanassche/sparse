typedef unsigned int __attribute__((bitwise)) bw_t;

struct SharedArr {
	int a[(int)(bw_t)1];
};

struct SharedTypeof {
	typeof((int)(bw_t)1) f;
};

struct PtrArr {
	int (*p)[(int)(bw_t)1];
};

void proto_arr_param(int a[(int)(bw_t)1]);
typeof((int)(bw_t)1) proto_typeof_ret(void);
typedef typeof((int)(bw_t)1) td_typeof_t;

static inline typeof((int)(bw_t)1) f_inline_typeof(void)
{
	return 1;
}

struct DeadOnlyArr {
	int a[(int)(bw_t)1];
};

struct DeadOnlyTypeof {
	typeof((int)(bw_t)1) f;
};

void dead_uses(void)
{
	if (0) {
		int v[__builtin_constant_p(f_inline_typeof()) + 1];
		struct SharedArr sa;
		struct SharedTypeof st;
		struct PtrArr pa;
		struct DeadOnlyArr da;
		struct DeadOnlyTypeof dt;
		td_typeof_t tdv = 0;

		proto_arr_param((int *)0);
		(void)proto_typeof_ret();
		(void)*pa.p;
		(void)v;
		(void)sa;
		(void)st;
		(void)da;
		(void)dt;
		(void)tdv;
	}
	switch (0) {
	case 1: {
		struct SharedArr sa;
		(void)sa;
		break;
	}
	}
}

int live_uses(void)
{
	struct SharedArr sa;
	struct SharedTypeof st;
	struct PtrArr pa;
	td_typeof_t tdv = 0;

	proto_arr_param((int *)0);
	(void)*pa.p;
	return (int)sizeof(sa) + st.f + tdv + proto_typeof_ret() + f_inline_typeof();
}

int live_uses_again(void)
{
	struct SharedArr sa;
	struct SharedTypeof st;
	struct PtrArr pa;
	td_typeof_t tdv = 0;

	proto_arr_param((int *)0);
	(void)*pa.p;
	return (int)sizeof(sa) + st.f + tdv + proto_typeof_ret() + f_inline_typeof();
}

/*
 * check-name: dead-branch-type-expr-warn-replay
 * check-command: sparse -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-branch-type-expr-warn-replay.c:4:21: warning: cast to restricted bw_t
dead-branch-type-expr-warn-replay.c:4:16: warning: cast from restricted bw_t
dead-branch-type-expr-warn-replay.c:8:22: warning: cast to restricted bw_t
dead-branch-type-expr-warn-replay.c:8:17: warning: cast from restricted bw_t
dead-branch-type-expr-warn-replay.c:17:22: warning: cast to restricted bw_t
dead-branch-type-expr-warn-replay.c:17:17: warning: cast from restricted bw_t
dead-branch-type-expr-warn-replay.c:15:34: warning: cast to restricted bw_t
dead-branch-type-expr-warn-replay.c:15:29: warning: cast from restricted bw_t
dead-branch-type-expr-warn-replay.c:12:24: warning: cast to restricted bw_t
dead-branch-type-expr-warn-replay.c:12:19: warning: cast from restricted bw_t
dead-branch-type-expr-warn-replay.c:16:14: warning: cast to restricted bw_t
dead-branch-type-expr-warn-replay.c:16:9: warning: cast from restricted bw_t
dead-branch-type-expr-warn-replay.c:19:28: warning: cast to restricted bw_t
dead-branch-type-expr-warn-replay.c:19:23: warning: cast from restricted bw_t
 * check-error-end
 */
