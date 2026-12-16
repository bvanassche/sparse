/*
 * Verify check_one_deferred_duplicate() does not set deferred_dup_done on a
 * shared preamble typedef when processing a TU1 deferred redeclaration, so
 * TU2 typedef-user attachment and typeof() deferral still work.
 */
f_t *p2;
typeof(f_t) fn2;
int proto_fn2(int, int);
typedef typeof(__builtin_choose_expr(
	__builtin_has_attribute(struct S, packed),
	proto_fn2, proto_fn2)) f_t;

void test_tu2_valid(void)
{
	p2(1, 2);
	fn2(1, 2);
}

void test_tu2_bad_arg(int *q)
{
	p2(q, 2);
	fn2(q, 2);
}

/*
 * check-name: preamble-deferred-dup-done-multi-tu
 * check-command: sparse -m64 -std=gnu11 -Wno-decl -include preamble-deferred-dup-done-multi-tu.inc preamble-deferred-dup-done-multi-tu-tu1.inc $file
 *
 * check-error-start
preamble-deferred-dup-done-multi-tu.c:21:12: warning: incorrect type in argument 1 (different base types)
preamble-deferred-dup-done-multi-tu.c:21:12:    expected int
preamble-deferred-dup-done-multi-tu.c:21:12:    got int *q
preamble-deferred-dup-done-multi-tu.c:22:13: warning: incorrect type in argument 1 (different base types)
preamble-deferred-dup-done-multi-tu.c:22:13:    expected int
preamble-deferred-dup-done-multi-tu.c:22:13:    got int *q
preamble-deferred-dup-done-multi-tu.c:21:12: warning: non size-preserving pointer to integer cast
preamble-deferred-dup-done-multi-tu.c:22:13: warning: non size-preserving pointer to integer cast
 * check-error-end
 */
