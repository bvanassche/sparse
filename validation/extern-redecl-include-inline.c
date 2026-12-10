/*
 * Evaluating a redeclared inline function during run_deferred_duplicate_checks()
 * in a -include preamble must not leak sym->accessed = 1 and drop subsequent
 * evaluation, warnings, or linearization in the main translation unit, nor
 * emit warnings for inline helpers that remain unused in the translation unit.
 */
int (*p1)(int) = helper;
int (*p2)(int) = self_redecl;
int (*p3)(int) = redecl2;

/*
 * check-name: extern-redecl-include-inline
 * check-command: sparse -Wno-decl -include extern-redecl-include-inline.inc $file
 *
 * check-error-start
extern-redecl-include-inline.c: note: in included file (through builtin):
extern-redecl-include-inline.inc:3:21: warning: shift too big (40) for type int
extern-redecl-include-inline.inc:19:37: warning: shift too big (40) for type int
extern-redecl-include-inline.inc:26:21: warning: shift too big (41) for type int
 * check-error-end
 */
