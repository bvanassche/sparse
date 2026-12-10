/*
 * When a TU-local layout freeze expires at the next translation unit boundary,
 * unfreeze_tu_layouts() must bump tag_def_gen so enclosing preamble structs
 * and arrays examined while the inner tag was frozen are re-examined with the
 * completed layout rather than keeping stale sizes and emitting width-mismatched
 * load/store IR.
 */
_Static_assert(_Alignof(struct box) == 16, "box align");
_Static_assert(sizeof(struct box) == 32, "box size");
_Static_assert(_Alignof(struct outer) == 16, "outer align");
_Static_assert(sizeof(struct outer) == 48, "outer size");
_Static_assert(sizeof(g_o.b) == sizeof(struct box), "member box size");
_Static_assert(sizeof(g_arr) == 2 * sizeof(struct box), "array size");

void tu2_read(void)
{
	g_b = g_o.b;
}

void tu2_write(void)
{
	g_o.b = g_b;
}

/*
 * check-name: reexam-init-freeze-tu-unfreeze
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./reexam-init-freeze-tu-unfreeze.inc ./reexam-init-freeze-tu-unfreeze-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): load\\.256
 * check-output-pattern(2): store\\.256
 * check-output-excludes: load\\.16
 * check-output-excludes: store\\.16
 */
