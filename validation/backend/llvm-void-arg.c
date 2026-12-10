/*
 * Passing a void expression to a variadic function or applying '!' to a
 * void expression is invalid. The frontend does not reject these, so
 * sparse-llvm must report an error instead of crashing.
 */
void gv(void);
int varfn(int a, ...);

int call_var_void(void)
{
	return varfn(1, gv());
}

int not_void(void)
{
	return !gv();
}

struct s_bad {
	int a;
};

double neg_bad(struct s_bad v)
{
	return -(double)v;
}

/*
 * check-name: llvm-void-arg
 * check-command: sparse-llvm -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
backend/llvm-void-arg.c:25:18: warning: cast from non-scalar
backend/llvm-void-arg.c:11:21: error: argument 2 has void type
backend/llvm-void-arg.c:16:19: error: invalid use of void expression
 * check-error-end
 */
