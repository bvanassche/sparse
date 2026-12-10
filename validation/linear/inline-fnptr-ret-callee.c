int inc(int x);
int dbl(int x);

static inline int (*get_fn(int k))(int)
{
	return k ? inc : dbl;
}

int foo(int x)
{
	return get_fn(1)(x);
}

/*
 * check-name: inline-fnptr-ret-callee
 * check-description: The callee expression of a call must be expanded
 *	such that a call of a static inline function in it is inlined.
 * check-command: test-linearize -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: call\\.32 .* inc, %arg1
 * check-output-excludes: call\\.64 .* get_fn
 */
