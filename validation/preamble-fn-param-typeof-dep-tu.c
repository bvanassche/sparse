/*
 * snapshot_raw_fn_sig() must remap references from later parameter types
 * (such as typeof(x) *) to the cloned parameter symbol so refreshing the
 * preamble signature across TUs does not emit unreplaced-symbol warnings or
 * freeze yp to TU1's type.
 */
void u2(void)
{
	short v = 0;

	f(v, &v, (void (*)(int))0);
}

/*
 * check-name: preamble-fn-param-typeof-dep-tu
 * check-command: sparse -std=gnu17 -Wno-decl -include preamble-fn-param-typeof-dep-tu.inc preamble-fn-param-typeof-dep-tu1.inc $file
 */
