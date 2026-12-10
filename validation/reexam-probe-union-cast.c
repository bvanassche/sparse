/*
 * clone_probe_expr_rec() must clone expr->cast_type for GCC union casts
 * (direct, typedef, and typeof) so probing inside _Generic or VLA dimensions
 * does not mutate the live union cast symbol's initializer or evaluated bit.
 */
union probe_u {
	int a;
	long long b;
};

typedef union probe_u probe_u_t;
extern union probe_u g_probe_u;

int test_generic_union_cast(int v)
{
	return _Generic(1, int: ({
		auto x = (union probe_u)v;
		_Static_assert(sizeof(x) == sizeof(union probe_u), "sz direct");
		x.a;
	}));
}

int test_generic_typeof_union_cast(int v)
{
	return _Generic(1, int: ({
		auto x = (typeof(g_probe_u))v;
		_Static_assert(sizeof(x) == sizeof(union probe_u), "sz typeof");
		x.a;
	}));
}

int test_vla_union_cast(int n, int v)
{
	int a[((probe_u_t)v).a + n];
	_Static_assert(_Alignof(typeof(a)) == _Alignof(int), "al vla");
	return (int)sizeof(a);
}

/*
 * check-name: reexam-probe-union-cast
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-pattern(2): store\\.32 *%arg1 -> 0\\[
 * check-output-contains: add\\.32.*%arg1, %arg2
 * check-output-excludes: store *VOID
 * check-output-excludes: ret\\.32 *\\$0$
 */
