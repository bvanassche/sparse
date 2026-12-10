int tu2_call(void)
{
	return used_blk_wrapper() + (int)sizeof(typeof(typeof(&h_gnu_tu2))) +
	       (int)sizeof(typeof(typeof(&h_fwd_tu2)));
}

/*
 * check-name: typeof-nested-inline-redecl-tu
 * check-command: sparse -std=gnu11 -Wno-decl -include ./typeof-nested-inline-redecl-tu.inc ./typeof-nested-inline-redecl-tu-tu1.inc $file
 *
 * check-error-start
./typeof-nested-inline-redecl-tu-tu1.inc: note: in included file (through builtin):
./typeof-nested-inline-redecl-tu.inc:52:18: warning: incorrect type in initializer (different base types)
./typeof-nested-inline-redecl-tu.inc:52:18:    expected int *p
./typeof-nested-inline-redecl-tu.inc:52:18:    got int
./typeof-nested-inline-redecl-tu.inc:40:18: warning: incorrect type in initializer (different base types)
./typeof-nested-inline-redecl-tu.inc:40:18:    expected int *p
./typeof-nested-inline-redecl-tu.inc:40:18:    got int
typeof-nested-inline-redecl-tu.c: note: in included file (through builtin):
./typeof-nested-inline-redecl-tu.inc:59:18: warning: incorrect type in initializer (different base types)
./typeof-nested-inline-redecl-tu.inc:59:18:    expected int *p
./typeof-nested-inline-redecl-tu.inc:59:18:    got int
./typeof-nested-inline-redecl-tu.inc:67:18: warning: incorrect type in initializer (different base types)
./typeof-nested-inline-redecl-tu.inc:67:18:    expected int *p
./typeof-nested-inline-redecl-tu.inc:67:18:    got int
./typeof-nested-inline-redecl-tu.inc:40:18: warning: incorrect type in initializer (different base types)
./typeof-nested-inline-redecl-tu.inc:40:18:    expected int *p
./typeof-nested-inline-redecl-tu.inc:40:18:    got int
 * check-error-end
 */
