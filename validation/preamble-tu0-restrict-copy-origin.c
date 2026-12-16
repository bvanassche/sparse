/*
 * Verify copy_type(SYM_RESTRICT) preserves tag_origin so same-underlying-type
 * clones across TU0/TU1 and intra-TU cache eviction compare equal, while
 * same_restrict_type() still rejects distinct underlying types (rank, bool,
 * enum vs int, and distinct enums) on LP64.
 */
struct __attribute__((packed)) sf {
	int x;
};

void test_same(bw_same_t x)
{
	g_same = x;
}

bw_g a;
_Static_assert(sizeof(a) == sizeof(unsigned short), "a examined");
enum __attribute__((aligned(16))) G : unsigned char;

void test_intra(bw_g b)
{
	a = b;
}

void test_distinct_underlying(bw_il il, bw_ll ll, bw_bu bu, bw_ei ei, bw_ee ee)
{
	g_il = il;
	g_ll = ll;
	g_bu = bu;
	g_ei = ei;
	g_ee = ee;
}

/*
 * check-name: preamble-tu0-restrict-copy-origin
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-restrict-copy-origin.inc $file
 *
 * check-error-start
preamble-tu0-restrict-copy-origin.c:27:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-copy-origin.c:27:14:    expected restricted bw_il [addressable] [toplevel] [usertype] g_il
preamble-tu0-restrict-copy-origin.c:27:14:    got restricted bw_il [usertype] il
preamble-tu0-restrict-copy-origin.c:28:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-copy-origin.c:28:14:    expected restricted bw_ll [addressable] [toplevel] [usertype] g_ll
preamble-tu0-restrict-copy-origin.c:28:14:    got restricted bw_ll [usertype] ll
preamble-tu0-restrict-copy-origin.c:29:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-copy-origin.c:29:14:    expected restricted bw_bu [addressable] [toplevel] [usertype] g_bu
preamble-tu0-restrict-copy-origin.c:29:14:    got restricted bw_bu [usertype] bu
preamble-tu0-restrict-copy-origin.c:30:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-copy-origin.c:30:14:    expected restricted bw_ei [addressable] [toplevel] [usertype] g_ei
preamble-tu0-restrict-copy-origin.c:30:14:    got restricted bw_ei [usertype] ei
preamble-tu0-restrict-copy-origin.c:31:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-copy-origin.c:31:14:    expected restricted bw_ee [addressable] [toplevel] [usertype] g_ee
preamble-tu0-restrict-copy-origin.c:31:14:    got restricted bw_ee [usertype] ee
 * check-error-end
 */
