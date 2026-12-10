/*
 * Expansion-phase inlining inside unevaluated builtins must not emit dead
 * out-of-line LLVM functions.
 */
static inline int dead_leaf(void)
{
	void *p = 0;

	return p != (void *)0;
}

static inline int dead_wrap(int x)
{
	int (*fp)(void) = &dead_leaf;

	return x ? fp() : 0;
}

static inline int rec_bcp(int x)
{
	return x > 0 ? rec_bcp(x - 1) : 1;
}

static inline int rec_cond(int x, int flag)
{
	return flag ? rec_cond(x, 0) : x;
}

static inline int rec_safe(int x)
{
	return x > 0 ? rec_safe(x - 1) : 1;
}

int foo(int x)
{
	return __builtin_constant_p(dead_wrap(x));
}

int foo_rec(int x)
{
	return __builtin_constant_p(rec_bcp(x));
}

int foo_cond(int x)
{
	return __builtin_constant_p(rec_cond(x, 0));
}

int foo_safe(int x)
{
	return __builtin_safe_p(rec_safe(x));
}

/*
 * check-name: llvm-inline-uneval-dead
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @foo(i32
 * check-output-contains: define i32 @foo_rec(i32
 * check-output-contains: define i32 @foo_cond(i32
 * check-output-contains: define i32 @foo_safe(i32
 * check-output-pattern(4): ret i32 0$
 * check-output-excludes: @dead_leaf
 * check-output-excludes: @rec_bcp
 * check-output-excludes: @rec_cond
 * check-output-excludes: @rec_safe
 */
