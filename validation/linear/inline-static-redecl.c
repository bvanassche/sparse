int helper(int x);

static inline int wrap(int x)
{
	return helper(x) + 1;
}

static int wrap(int x);

int foo(int x)
{
	return wrap(x);
}

/*
 * check-name: inline-static-redecl
 * check-description: A call through a later non-inline declaration of a
 *	static inline function must be inlined.
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: call\\.32 .* helper, %arg1
 * check-output-contains: add\\.32 .* \\$1
 * check-output-excludes: call\\.32 .* wrap
 */
