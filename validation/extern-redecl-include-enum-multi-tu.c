/*
 * Completing a -include preamble NS_STRUCT tag in TU1 updates sym->pos into
 * TU1's stream; lookup_symbol() must still find that global_scope tag in TU2
 * rather than hiding it as an earlier-TU symbol.
 */
int tu2_read_shared_e(void)
{
	enum shared_e x = g_shared_e;
	enum gnu_e *p = g_gnu_ep;
	return (int)x + (p != (void *)0);
}

/*
 * check-name: extern-redecl-include-enum-multi-tu
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./extern-redecl-include-enum-multi-tu.inc ./extern-redecl-include-enum-multi-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^tu2_read_shared_e:
 * check-output-pattern(2): load\\.32.*g_shared_e
 * check-output-contains: load\\.[0-9]*.*g_gnu_ep
 * check-output-contains: ret\\.32
 * check-output-excludes: VOID
 */
