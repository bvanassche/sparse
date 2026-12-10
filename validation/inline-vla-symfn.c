/*
 * Verify inline.c:copy_type() duplicates SYM_FN return/parameter VLA types
 * (including prototype-scope param-to-param references) and copy_expression()
 * collects/unsets local symbols inside already-inlined EXPR_STATEMENTs.
 */
static inline int vla_helper(int x)
{
	return x + 1;
}

static inline int param_vla_fn(int n, char (*p)[1]);
static inline int param_vla_fn(int n, char (*p)[vla_helper(n)])
{
	return (int)sizeof(*p);
}

int (*fp_param_vla)(int, char (*)[1]) = param_vla_fn;

int call_param_vla(int n)
{
	return param_vla_fn(n, (void *)0) + param_vla_fn(n + 10, (void *)0);
}

static inline int symfn_vla_local(int n)
{
	char (*(*fp)(void))[n] = (void *)0;
	return (int)sizeof(*fp());
}

int call_symfn_const(void)
{
	return symfn_vla_local(7);
}

int call_symfn_var(int a)
{
	return symfn_vla_local(a);
}

static inline int symfn_vla_param(int n, char (*(*fp)(void))[n])
{
	return (int)sizeof(*fp());
}

int call_symfn_param_var(int a)
{
	return symfn_vla_param(a, (void *)0);
}

int call_symfn_param_const(void)
{
	return symfn_vla_param(9, (void *)0);
}

static inline int symfn_proto_selfref(int a)
{
	void (*fp)(int n, typeof(n) x, char (*p)[n]) = (void *)0;
	char buf[4];
	if (0)
		fp(4, a, &buf);
	return a;
}

int call_proto_selfref(int x)
{
	return symfn_proto_selfref(x) + symfn_proto_selfref(x);
}

/*
 * check-name: inline-vla-symfn
 * check-command: test-linearize -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.32 *%arg1$
 * check-output-contains: ret\\.32 *\\$7$
 * check-output-contains: ret\\.32 *\\$9$
 * check-output-excludes: UNDEF
 * check-output-excludes: END
 */
