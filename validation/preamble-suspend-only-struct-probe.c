/*
 * Verify preamble structs and globals depending on a suspend_only TU1-defined
 * attribute-bearing fixed-type enum are recorded in tu_preamble_nodes so TU0
 * probes in both TU1 and TU2 observe TU0's pre-definition layout while TU2
 * keeps TU1's persisted alignment.
 */
_Static_assert(_Alignof(g_box) == 16, "tu2 g_box align 16");

void tu2_call(int *p)
{
	call_f(p);
}

/*
 * check-name: preamble-suspend-only-struct-probe
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-suspend-only-struct-probe.inc preamble-suspend-only-struct-probe-tu1.inc $file
 */
