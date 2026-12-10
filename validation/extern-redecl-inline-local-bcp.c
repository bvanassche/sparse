/*
 * Deferred duplicate checks on block-scope externs referencing an enclosing
 * inline function's locals/parameters must not examine and mutate the
 * un-cloned inline_stmt in place before inline_function() clones it, or
 * __builtin_constant_p(n) would fold to 0 and turn sizeof(a) from 16 into 32.
 */
static inline int h(int n)
{
	int a[__builtin_constant_p(n) ? 4 : 8];
	extern int f(int (*p)[sizeof(a)]);
	extern int f(int (*p)[sizeof(a)]);
	(void)f;
	return sizeof(a);
}

int caller(void)
{
	return h(1);
}

static inline int h_cross(int n)
{
	int a[__builtin_constant_p(n) ? 4 : 8];
	extern typeof(a) g_arr;
	(void)g_arr;
	return sizeof(a);
}

int g_arr[4];

int caller_cross(void)
{
	return h_cross(1);
}

/*
 * check-name: extern-redecl-inline-local-bcp
 * check-command: test-linearize -std=gnu11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.32[[:space:]]*\\$16
 * check-output-excludes: \\$32
 */
