/*
 * TU1 attributes on an undefined fixed-type preamble enum must not leak into
 * TU2 through transitive SYM_RESTRICT, SYM_ARRAY, or struct wrappers, nor
 * through inline helper copies.
 */
_Static_assert(_Alignof(g_bw) == 1, "g_bw align");
_Static_assert(_Alignof(g_arr) == 1, "g_arr align");
_Static_assert(_Alignof(g_s) == _Alignof(int), "g_s align");
_Static_assert(sizeof(g_s) == 2 * sizeof(int), "g_s size");

bw_e *p_bw = &g_bw;

int use2(void)
{
	return *p_bw == g_bw ? hdr_bw_align() : 0;
}

/*
 * check-name: preamble-enum-fixed-transitive-tu
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include preamble-enum-fixed-transitive-tu.inc preamble-enum-fixed-transitive-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32[[:space:]]*\\$48
 * check-output-excludes: \\$16
 */
