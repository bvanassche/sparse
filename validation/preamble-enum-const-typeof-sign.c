/*
 * enum_expr_value() must unwrap eval->ctype before unprobe_type() retargets
 * anonymous SYM_NODE wrappers back to unexamined preamble SYM_RESTRICT nodes,
 * preserving signedness for negative const typeof bitwise enumerators.
 */
_Static_assert((enum E2)-1 < 0, "E2 signed");
_Static_assert(X == -1, "X signed -1");

/*
 * check-name: preamble-enum-const-typeof-sign
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-enum-const-typeof-sign.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
preamble-enum-const-typeof-sign.inc:7:14: warning: mixed bitwiseness
preamble-enum-const-typeof-sign.inc:12:13: warning: mixed bitwiseness
 * check-error-end
 */
