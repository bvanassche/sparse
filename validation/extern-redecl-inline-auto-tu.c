/*
 * Deferred duplicate checks on a block-scope extern redeclaring an earlier
 * automatic local inside a preamble static inline function must not evaluate
 * the uncloned template local (neither warning for unused inline helpers nor
 * leaking evaluated = 1 across translation units).
 */
extern int f_conf(void);
extern double f_conf(void);

int tu2_ext(void)
{
	int *m = 1;
	return f_ext_used(2) + (int)(long)m;
}

/*
 * check-name: extern-redecl-inline-auto-tu
 * check-command: sparse -Wno-decl -include ./extern-redecl-inline-auto-tu.inc ./extern-redecl-inline-auto-tu-tu1.inc $file
 *
 * check-error-start
./extern-redecl-inline-auto-tu-tu1.inc: note: in included file (through builtin):
./extern-redecl-inline-auto-tu.inc:12:28: warning: incorrect type in initializer (different base types)
./extern-redecl-inline-auto-tu.inc:12:28:    expected int *p
./extern-redecl-inline-auto-tu.inc:12:28:    got int n
extern-redecl-inline-auto-tu.c:12:18: warning: incorrect type in initializer (different base types)
extern-redecl-inline-auto-tu.c:12:18:    expected int *m
extern-redecl-inline-auto-tu.c:12:18:    got int
extern-redecl-inline-auto-tu.c:8:15: error: symbol 'f_conf' redeclared with different type (different base types):
extern-redecl-inline-auto-tu.c:8:15:    double extern [addressable] [toplevel] f_conf( ... )
extern-redecl-inline-auto-tu.c:7:12: note: previously declared as:
extern-redecl-inline-auto-tu.c:7:12:    int extern [addressable] [signed] [toplevel] f_conf( ... )
extern-redecl-inline-auto-tu.c: note: in included file (through builtin):
./extern-redecl-inline-auto-tu.inc:12:28: warning: incorrect type in initializer (different base types)
./extern-redecl-inline-auto-tu.inc:12:28:    expected int *p
./extern-redecl-inline-auto-tu.inc:12:28:    got int n
 * check-error-end
 */
