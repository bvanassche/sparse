/*
 * refresh_preamble_fn_sig() must isolate copy state when refreshing block
 * externs referencing local parameters, avoid snapshotting unexamined
 * block externs as TU0 definitions, and preserve MOD_EXTERN and attributes
 * when adopting a TU0 preamble object definition's base type.
 */
void u2(void)
{
	h_ext(1, 2);
}

/*
 * check-name: preamble-block-extern-tu0-def-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-block-extern-tu0-def-tu.inc preamble-block-extern-tu0-def-tu1.inc $file
 */
