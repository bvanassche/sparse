/*
 * symbol_tag_origin() must unwrap non-initializer SYM_TYPEOF /
 * SYM_TYPEOF_UNQUAL chains over fixed-type enums so TU0 snapshots of
 * typedef typeof(enum E) __bitwise match TU1's enum_tag_restrict identity.
 */
enum __bitwise E1 : unsigned short;
enum __bitwise E2 : unsigned short;

void test_tu1(bw_direct d, enum E1 e1, bw_typeof t, enum E2 e2)
{
	g_direct = d;
	g_direct = e1;
	bw_direct *pd = &g_direct;

	g_typeof = t;
	g_typeof = e2;
	bw_typeof *pt = &g_typeof;

	(void)pd;
	(void)pt;
}

/*
 * check-name: preamble-tu0-typeof-fixed-enum-bitwise
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wbitwise-pointer -Wno-decl -include preamble-tu0-typeof-fixed-enum-bitwise.inc $file
 */
