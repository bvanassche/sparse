/*
 * A conditional expression with a statement expression as condition and with
 * incompatible operands must be reported without crashing if thread-safety
 * analysis is enabled.
 */
static int f(int *a, long *b)
{
	return ({ 1; }) ? a : b;
}

/*
 * check-name: thread-safety statement expression condition with incompatible arms
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-stmt-expr-cond-err.c:8:25: error: incompatible types in conditional expression (different type sizes):
thread-safety-stmt-expr-cond-err.c:8:25:    int *
thread-safety-stmt-expr-cond-err.c:8:25:    long *
 * check-error-end
 */
