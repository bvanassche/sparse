static int helper(int x)
{
	return x + 1;
}

static inline int rec(int x)
{
	return x > 0 ? rec(x - 1) : helper(x);
}

static inline int odd(int x);

static inline int even(int x)
{
	return x > 0 ? odd(x - 1) : helper(x);
}

static inline int odd(int x)
{
	return x > 0 ? even(x - 1) : helper(x + 10);
}

static inline int inc(int x)
{
	return x + 1;
}

static inline int call_inc(int x)
{
	int (*volatile p)(int) = &inc;

	return p(x);
}

int foo(int x)
{
	return rec(x) + even(x) + call_inc(x);
}

/*
 * check-name: llvm-inline-recursive
 * check-description: Emit an out-of-line copy of a static inline function
 *	that is called recursively or whose address is taken in the body of
 *	an inlined function.
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define internal i32 @rec(i32
 * check-output-contains: define internal i32 @even(i32
 * check-output-contains: define internal i32 @inc(i32
 * check-output-excludes: ^declare
 */
