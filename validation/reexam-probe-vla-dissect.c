/*
 * Mutually-referential sizeof() inside probed array dimensions must not
 * construct a cyclic expression AST that overflows test-dissect.
 */
struct MutualDissect {
	typeof(int[sizeof(typeof(((struct MutualDissect *)0)->b))]) a;
	typeof(int[sizeof(typeof(((struct MutualDissect *)0)->a))]) b;
};
struct MutualDissect g_md;

int f_mutual_dissect(void)
{
	return g_md.a[0];
}

int f_self_vla_dissect(int n)
{
	struct S1 {
		typeof(int[sizeof(typeof(((struct S1 *)0)->a)) + n]) a;
	};
	struct S1 s1;

	return sizeof(s1.a);
}

int f_self_vla_single_dissect(int n)
{
	struct S2 {
		typeof(int[sizeof(((struct S2 *)0)->a) + n]) a;
	};
	struct S2 s2;

	return sizeof(s2.a);
}

/*
 * check-name: reexam-probe-vla-dissect
 * check-command: test-dissect -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: def   m MutualDissect\\.a  *int \\[-4\\]$
 * check-output-contains: def   m MutualDissect\\.b  *int \\[-4\\]$
 * check-output-contains: 29:58  f_self_vla_single_dissect -r- \\. v n  *int
 * check-output-excludes: int \\[-1\\]
 * check-error-ignore
 */
