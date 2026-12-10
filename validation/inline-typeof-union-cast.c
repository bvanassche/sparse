/*
 * GCC union casts through an examined typedef-of-typeof inside a static inline
 * must clone cast_type on each inlining so repeated calls do not overwrite the
 * shared typedef's initializer and miscompile to the first argument.
 */
union u { int a; float b; };
extern union u g_u;
typedef typeof(g_u) u_to_t;

static inline int use_td_to(int x)
{
	return ((u_to_t)x).a;
}

int test_sum(void)
{
	(void)sizeof(u_to_t);
	return use_td_to(10) + use_td_to(20);
}

/*
 * check-name: inline-typeof-union-cast
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32[[:space:]]*\\$30
 */
