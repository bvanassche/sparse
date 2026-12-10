/*
 * type_needs_typeof_defer_rec() must preserve ptr_budget across a SYM_PTR
 * carrying deferred_f_modifiers so fp_u_t inside an unused static inline in
 * TU2 stays deferred and does not leak h_unused into TU2, while fp_used_t
 * retains noreturn and replays h_used when actually used.
 */
static inline void unused_tu2(void)
{
	fp_u_t p1 = (void *)0;
	typeof(fp_u_t) p2 = (void *)0;
	typeof(fn_u_t) * __attribute__((noreturn)) p3 = (void *)0;

	(void)p1;
	(void)p2;
	(void)p3;
}

int tu2_used(void)
{
	fp_used_t p = (void *)0;
	typeof(fp_used_t) q = (void *)0;

	_Static_assert(__builtin_has_attribute(p, noreturn) == 1, "noreturn p");
	_Static_assert(__builtin_has_attribute(q, noreturn) == 1, "noreturn q");
	return p == (void *)0 && q == (void *)0;
}

/*
 * check-name: typeof-nested-fnptr-noreturn-tu
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./typeof-nested-fnptr-noreturn-tu.inc ./typeof-nested-fnptr-noreturn-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^tu2_used:
 * check-output-contains: ^h_used:
 * check-output-excludes: ^h_unused:
 */
