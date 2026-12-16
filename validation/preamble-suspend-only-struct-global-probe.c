/*
 * Defining a forward-declared preamble struct or union with attributes
 * (noderef, address_space) must record dependent preamble globals in
 * tu_preamble_nodes so TU0 probes suspend those inherited attributes cleanly.
 */
struct Tag {
	int x;
} __attribute__((noderef, address_space(1)));

union UTag {
	int x;
} __attribute__((noderef, address_space(1)));

int touch(void)
{
	return (int)sizeof(g_t) + (int)sizeof(g_u);
}

int test_probes(void)
{
	return probe_tag(1) + probe_utag(2);
}

/*
 * check-name: preamble-suspend-only-struct-global-probe
 * check-command: sparse -m64 -std=gnu23 -Wno-decl -include preamble-suspend-only-struct-global-probe.inc $file
 */
