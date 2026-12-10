static int inc(int x)
{
	return x + 1;
}

static int dbl(int x)
{
	return 2 * x;
}

static inline int (*get_fn(int k))(int)
{
	return k ? inc : dbl;
}

static inline int idx(int x)
{
	return x & 1;
}

int foo(int x, int (*tbl[2])(int))
{
	return get_fn(1)(x) + get_fn(0)(x) + tbl[idx(x)](x);
}

/*
 * check-name: llvm-inline-fnptr-ret-callee
 * check-description: A static inline function that is called in the
 *	callee expression of another call must be inlined instead of
 *	referencing an undefined function.
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @foo(
 * check-output-excludes: ^declare
 */
