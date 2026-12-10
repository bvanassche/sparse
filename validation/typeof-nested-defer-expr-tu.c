/*
 * expr_needs_typeof_defer() must propagate deref_depth through non-symbol
 * calls, assignments, pre/post increment/decrement, and GNU elvis (?:) so
 * unused preamble typeof(typeof(...)) does not prematurely access helpers in
 * TU1 and still replays them in TU2.
 */
int (*p1)(void) = h_call_mem;
int (*p2)(void) = h_paren_call;
int (*p3)(void) = h_assign;
int (*p4)(void) = h_postinc;
int (*p5)(void) = h_preinc;
int (*p6)(void) = h_elvis;

/*
 * check-name: typeof-nested-defer-expr-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-nested-defer-expr-tu.inc ./typeof-nested-defer-expr-tu-tu1.inc $file
 *
 * check-error-start
typeof-nested-defer-expr-tu.c: note: in included file (through builtin):
./typeof-nested-defer-expr-tu.inc:1:47: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-expr-tu.inc:1:47:    expected int *p
./typeof-nested-defer-expr-tu.inc:1:47:    got int
./typeof-nested-defer-expr-tu.inc:2:49: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-expr-tu.inc:2:49:    expected int *p
./typeof-nested-defer-expr-tu.inc:2:49:    got int
./typeof-nested-defer-expr-tu.inc:3:45: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-expr-tu.inc:3:45:    expected int *p
./typeof-nested-defer-expr-tu.inc:3:45:    got int
./typeof-nested-defer-expr-tu.inc:4:46: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-expr-tu.inc:4:46:    expected int *p
./typeof-nested-defer-expr-tu.inc:4:46:    got int
./typeof-nested-defer-expr-tu.inc:5:45: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-expr-tu.inc:5:45:    expected int *p
./typeof-nested-defer-expr-tu.inc:5:45:    got int
./typeof-nested-defer-expr-tu.inc:6:44: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-expr-tu.inc:6:44:    expected int *p
./typeof-nested-defer-expr-tu.inc:6:44:    got int
 * check-error-end
 */
