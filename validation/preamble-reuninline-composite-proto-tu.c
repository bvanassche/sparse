/*
 * fn_inline_uses_tu_types() must inspect sym->visible_same and
 * reuninline_preamble_symbol() must re-run inherit_composite_prototype() so
 * unprototyped preamble static inline definitions inherit TU-specific
 * callback prototypes from prior preamble prototypes in every TU.
 */
enum __attribute__((aligned(16))) G : unsigned char;

void u2(void)
{
	h_inl((void (*)(long *))0);
}

/*
 * check-name: preamble-reuninline-composite-proto-tu
 * check-command: sparse -std=gnu17 -Wno-decl -include preamble-reuninline-composite-proto-tu.inc preamble-reuninline-composite-proto-tu1.inc $file
 *
 * check-error-start
preamble-reuninline-composite-proto-tu1.inc: note: in included file (through builtin):
preamble-reuninline-composite-proto-tu.inc:7:13: warning: incorrect type in argument 1 (different type sizes)
preamble-reuninline-composite-proto-tu.inc:7:13:    expected short *
preamble-reuninline-composite-proto-tu.inc:7:13:    got int *
preamble-reuninline-composite-proto-tu.c: note: in included file (through builtin):
preamble-reuninline-composite-proto-tu.inc:7:13: warning: incorrect type in argument 1 (different type sizes)
preamble-reuninline-composite-proto-tu.inc:7:13:    expected long *
preamble-reuninline-composite-proto-tu.inc:7:13:    got int *
 * check-error-end
 */
