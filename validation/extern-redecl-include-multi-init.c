/*
 * A declaration in a -include preamble must not hide the initializer from an
 * earlier translation unit.
 */
int x = 2;
long y = 2;

/*
 * check-name: multiple initializers with a preamble declaration
 * check-command: sparse -Wno-decl -include ./extern-redecl-include-multi-init.inc ./extern-redecl-include-multi-init-tu1.inc $file
 *
 * check-error-start
extern-redecl-include-multi-init.c:5:5: error: symbol 'x' has multiple initializers (originally initialized at ./extern-redecl-include-multi-init-tu1.inc:1)
extern-redecl-include-multi-init.c:6:6: error: symbol 'y' has multiple initializers (originally initialized at ./extern-redecl-include-multi-init-tu1.inc:2)
extern-redecl-include-multi-init.c:6:6: error: symbol 'y' redeclared with different type (different type sizes):
extern-redecl-include-multi-init.c:6:6:    long [addressable] [toplevel] y
extern-redecl-include-multi-init.c: note: in included file:
./extern-redecl-include-multi-init-tu1.inc:2:5: note: previously declared as:
./extern-redecl-include-multi-init-tu1.inc:2:5:    int [addressable] [toplevel] y
 * check-error-end
 */
