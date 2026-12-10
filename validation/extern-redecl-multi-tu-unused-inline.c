/*
 * Deferred duplicate checks must not evaluate an unused inline function
 * solely because an earlier translation unit declared the same identifier,
 * while still reporting conflicts against a -include preamble declaration
 * chained behind an earlier translation unit's declaration.
 */
extern int unused_ext_inline(void);
extern inline __attribute__((gnu_inline)) int unused_ext_inline(void)
{
	int *p = 1;
	return 2;
}

extern void *pre_conflict;

/*
 * check-name: extern-redecl-multi-tu-unused-inline
 * check-command: sparse -Wno-decl -include ./extern-redecl-multi-tu-unused-inline-pre.inc ./extern-redecl-multi-tu-unused-inline.inc $file
 *
 * check-error-start
extern-redecl-multi-tu-unused-inline.c:14:13: error: symbol 'pre_conflict' redeclared with different type (different base types):
extern-redecl-multi-tu-unused-inline.c:14:13:    void *extern [addressable] [toplevel] pre_conflict
extern-redecl-multi-tu-unused-inline.c: note: in included file (through builtin):
./extern-redecl-multi-tu-unused-inline-pre.inc:1:12: note: previously declared as:
./extern-redecl-multi-tu-unused-inline-pre.inc:1:12:    int extern [addressable] [toplevel] pre_conflict
 * check-error-end
 */
