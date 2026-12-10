static int helper(int x)
{
	return x + 1;
}

static inline int wrap(int x)
{
	return helper(x);
}

static int wrap(int x);

int foo(int x)
{
	return wrap(x);
}

/*
 * check-name: llvm-inline-static-redecl
 * check-description: A call through a later non-inline declaration of a
 *	static inline function must be inlined instead of referencing an
 *	undefined function.
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: call i32 @helper(i32
 * check-output-excludes: call i32 @wrap
 */
