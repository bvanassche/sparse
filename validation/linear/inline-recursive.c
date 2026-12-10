int helper(int x);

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
 * check-name: inline-recursive
 * check-description: Emit an out-of-line copy of a static inline function
 *	that is called recursively or whose address is taken in the body of
 *	an inlined function.
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^rec:
 * check-output-contains: ^even:
 * check-output-contains: ^inc:
 * check-output-excludes: ^odd:
 * check-output-excludes: ^call_inc:
 */
