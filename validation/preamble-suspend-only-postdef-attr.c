/*
 * Verify TU2 post-definition designated_init and transparent_union attributes
 * added to preamble tags that became suspend_only in TU1 are reverted at the
 * TU2->TU3 boundary so they do not leak into TU3.
 */
void g(union U u);

void test_tu3(void)
{
	struct S s = { 1, 2 };

	(void)s;
	g(42);
}

/*
 * check-name: preamble-suspend-only-postdef-attr
 * check-command: sparse -Wdesignated-init -Wno-decl -include preamble-suspend-only-postdef-attr.inc preamble-suspend-only-postdef-attr-tu1.inc preamble-suspend-only-postdef-attr-tu2.inc $file
 *
 * check-error-start
preamble-suspend-only-postdef-attr.c:13:11: warning: incorrect type in argument 1 (invalid types)
preamble-suspend-only-postdef-attr.c:13:11:    expected union U u
preamble-suspend-only-postdef-attr.c:13:11:    got int
 * check-error-end
 */
