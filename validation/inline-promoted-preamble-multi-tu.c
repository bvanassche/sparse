/*
 * Inline definitions in the -include preamble that are external definitions
 * are shared by all translation units. Verify that these are emitted only
 * once, even if these are recursive or call a static function defined in
 * each translation unit.
 */
static int tu_static(int x)
{
	return x + 20;
}

int c2(int x)
{
	return pre_prom_rec(x) + pre_gnu_rec(x) + pre_tu_callee(x);
}

int (*get_tu_callee(void))(int)
{
	return pre_tu_callee;
}

/*
 * check-name: inline-promoted-preamble-multi-tu
 * check-command: test-linearize -Wno-decl -include ./inline-promoted-preamble-multi-tu.inc ./inline-promoted-preamble-multi-tu-tu1.inc ./inline-promoted-preamble-multi-tu-tu2.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): ^pre_prom_rec:$
 * check-output-pattern(1): ^pre_gnu_rec:$
 * check-output-pattern(1): ^pre_tu_callee:$
 * check-output-pattern(3): ^tu_static:$
 */
