/*
 * An explicit extern inline declaration or definition in a translation unit
 * must not hide an earlier translation unit's non-inline definition or
 * initializer from subsequent non-inline declarations or definitions.
 */
void f2(void) { }
int v1 = 2;

/*
 * check-name: extern-redecl-extern-inline-multi-tu
 * check-command: sparse -Wno-decl ./extern-redecl-extern-inline-multi-tu-tu1.inc ./extern-redecl-extern-inline-multi-tu-tu2.inc $file
 *
 * check-error-start
./extern-redecl-extern-inline-multi-tu-tu2.inc:2:6: warning: multiple definitions for function 'f1'
./extern-redecl-extern-inline-multi-tu-tu2.inc: note: in included file:
./extern-redecl-extern-inline-multi-tu-tu1.inc:2:6:  the previous one is here
./extern-redecl-extern-inline-multi-tu-tu2.inc:2:6: error: symbol 'f1' redeclared with different type (different base types):
./extern-redecl-extern-inline-multi-tu-tu2.inc:2:6:    long extern [addressable] [signed] [toplevel] f1( ... )
./extern-redecl-extern-inline-multi-tu-tu1.inc:2:6: note: previously declared as:
./extern-redecl-extern-inline-multi-tu-tu1.inc:2:6:    void extern [addressable] [toplevel] f1( ... )
extern-redecl-extern-inline-multi-tu.c:6:6: warning: multiple definitions for function 'f2'
extern-redecl-extern-inline-multi-tu.c: note: in included file:
./extern-redecl-extern-inline-multi-tu-tu1.inc:4:6:  the previous one is here
extern-redecl-extern-inline-multi-tu.c:7:5: error: symbol 'v1' has multiple initializers (originally initialized at ./extern-redecl-extern-inline-multi-tu-tu1.inc:5)
 * check-error-end
 */
