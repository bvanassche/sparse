int tu2(void)
{
	int *q = 1;
	return dup_inl_f(2) + dup_inl_auto_stat(2) + (int)(long)q;
}

int tu2_conflicts(void)
{
	return dup_inl_ext() + dup_inl_stat();
}

/*
 * check-name: dup-defs-inline-tu
 * check-command: sparse -Wno-decl -include ./dup-defs-inline-tu.inc ./dup-defs-inline-tu-tu1.inc $file
 *
 * check-error-start
./dup-defs-inline-tu-tu1.inc: note: in included file (through builtin):
./dup-defs-inline-tu.inc:5:24: warning: incorrect type in initializer (different base types)
./dup-defs-inline-tu.inc:5:24:    expected int *p
./dup-defs-inline-tu.inc:5:24:    got int n
./dup-defs-inline-tu.inc:26:24: warning: incorrect type in initializer (different base types)
./dup-defs-inline-tu.inc:26:24:    expected int *p
./dup-defs-inline-tu.inc:26:24:    got int n
dup-defs-inline-tu.c:3:18: warning: incorrect type in initializer (different base types)
dup-defs-inline-tu.c:3:18:    expected int *q
dup-defs-inline-tu.c:3:18:    got int
dup-defs-inline-tu.c: note: in included file (through builtin):
./dup-defs-inline-tu.inc:5:24: warning: incorrect type in initializer (different base types)
./dup-defs-inline-tu.inc:5:24:    expected int *p
./dup-defs-inline-tu.inc:5:24:    got int n
./dup-defs-inline-tu.inc:26:24: warning: incorrect type in initializer (different base types)
./dup-defs-inline-tu.inc:26:24:    expected int *p
./dup-defs-inline-tu.inc:26:24:    got int n
./dup-defs-inline-tu.inc:13:13: error: symbol 'x' redeclared with different type (different base types):
./dup-defs-inline-tu.inc:13:13:    int x
./dup-defs-inline-tu.inc:12:23: note: previously declared as:
./dup-defs-inline-tu.inc:12:23:    double extern x
./dup-defs-inline-tu.inc:20:13: error: symbol 'y' has multiple initializers (originally initialized at ./dup-defs-inline-tu.inc:19)
 * check-error-end
 */
