/*
 * suspend_tu_preamble_enums()/resume_tu_preamble_enums() must suspend and
 * restore tu_collapsed_restricts and tu_preamble_nodes alongside
 * tu_bitwise_enums so TU0 probes see TU0 layouts/types without poisoning TU2.
 */
_Static_assert(sizeof(struct Box) == 8, "TU2 Box size 8");
_Static_assert(__builtin_offsetof(struct Box, x) == 4, "TU2 Box.x offset 4");

void test_tu2(void)
{
	enum E e = 1;
	bw_e b = 1;

	(void)e;
	(void)b;
}

/*
 * check-name: preamble-suspend-collapsed-and-nodes
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-suspend-collapsed-and-nodes.inc preamble-suspend-collapsed-and-nodes-tu1.inc $file
 *
 * check-error-start
preamble-suspend-collapsed-and-nodes.c:12:18: warning: incorrect type in initializer (different base types)
preamble-suspend-collapsed-and-nodes.c:12:18:    expected restricted E [usertype] b
preamble-suspend-collapsed-and-nodes.c:12:18:    got int
 * check-error-end
 */
