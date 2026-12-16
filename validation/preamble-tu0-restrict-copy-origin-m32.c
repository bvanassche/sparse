/*
 * Verify same_restrict_type() still distinguishes int vs long on ILP32 (-m32)
 * when copy_type(SYM_RESTRICT) preserves tag_origin.
 */
struct __attribute__((packed)) sf {
	int x;
};

void test_ilp32_rank(bw_il il)
{
	g_il = il;
}

/*
 * check-name: preamble-tu0-restrict-copy-origin-m32
 * check-command: sparse -m32 -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-restrict-copy-origin.inc $file
 *
 * check-error-start
preamble-tu0-restrict-copy-origin-m32.c:11:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-copy-origin-m32.c:11:14:    expected restricted bw_il [addressable] [toplevel] [usertype] g_il
preamble-tu0-restrict-copy-origin-m32.c:11:14:    got restricted bw_il [usertype] il
 * check-error-end
 */
