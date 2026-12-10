/*
 * A tag that is completed with a context-dependent member makes the symbols
 * of which the type depends on that tag context-dependent. These cases are
 * kept apart from extern-redecl-c23-auto.c since a single context-dependent
 * tag enables a slower check for all declarations in a translation unit.
 */
static inline int blk_c23_auto_fwd_struct(int n, ...)
{
	__builtin_va_list ap;
	struct S;
	struct S *p = (void *)0;
	struct S {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	auto local = p->a;
	extern typeof(local) b_c23_tag;
	extern typeof(local) b_c23_tag;

	(void)p;
	return b_c23_tag;
}

int call_blk_c23_auto_fwd_struct(void)
{
	return blk_c23_auto_fwd_struct(1, 2);
}

static inline int blk_c23_constexpr_fwd_struct(int n, ...)
{
	__builtin_va_list ap;
	struct S2;
	struct S2 *p = (void *)0;
	struct S2 {
		typeof(({ __builtin_va_start(ap, n); __builtin_va_end(ap); 0; })) a;
	};
	constexpr int c = sizeof(*p);
	extern int b_c23_ce_tag[c];
	extern int b_c23_ce_tag[sizeof(int)];

	(void)p;
	return b_c23_ce_tag[0];
}

int call_blk_c23_constexpr_fwd_struct(void)
{
	return blk_c23_constexpr_fwd_struct(1, 2);
}
/*
 * check-name: extern-redecl-c23-auto-tag
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
