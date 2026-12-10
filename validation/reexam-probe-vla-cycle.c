/*
 * Self-referential and mutually-referential sizeof() inside probed VLA array
 * dimensions must not create cyclic expression ASTs in evaluate_sizeof().
 */
int f_self_vla(int n)
{
	struct S1 {
		typeof(int[sizeof(typeof(((struct S1 *)0)->a)) + n]) a;
	};
	struct S1 s1;

	return sizeof(s1.a);
}

int f_self_vla_single(int n)
{
	struct S2 {
		typeof(int[sizeof(((struct S2 *)0)->a) + n]) a;
	};
	struct S2 s2;

	return sizeof(s2.a);
}

struct MutualVla {
	typeof(int[sizeof(typeof(((struct MutualVla *)0)->b))]) a;
	typeof(int[sizeof(typeof(((struct MutualVla *)0)->a))]) b;
};
struct MutualVla g_mv;

int f_mutual_vla(void)
{
	return g_mv.a[0];
}

/*
 * check-name: reexam-probe-vla-cycle
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
reexam-probe-vla-cycle.c:8:41: error: recursive typeof
reexam-probe-vla-cycle.c:8:28: error: cannot size expression
reexam-probe-vla-cycle.c:18:28: error: recursive typeof
reexam-probe-vla-cycle.c:18:56: error: bad constant expression type
reexam-probe-vla-cycle.c:27:33: error: recursive typeof
reexam-probe-vla-cycle.c:27:20: error: cannot size expression
reexam-probe-vla-cycle.c:26:65: error: flexible array member 'a' is not last
 * check-error-end
 */
