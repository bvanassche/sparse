/*
 * Conflicts within a file that is included with -include and conflicts
 * between such a file and the translation unit must be reported.
 */
extern long inc_and_file;

/*
 * check-name: extern-redecl-include
 * check-command: sparse -Wno-decl -include ./extern-redecl-include.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
./extern-redecl-include.inc:2:13: error: symbol 'inc_twice' redeclared with different type (different type sizes):
./extern-redecl-include.inc:2:13:    long extern [addressable] [toplevel] inc_twice
./extern-redecl-include.inc:1:12: note: previously declared as:
./extern-redecl-include.inc:1:12:    int extern [addressable] [toplevel] inc_twice
extern-redecl-include.c:5:13: error: symbol 'inc_and_file' redeclared with different type (different type sizes):
extern-redecl-include.c:5:13:    long extern [addressable] [toplevel] inc_and_file
extern-redecl-include.c: note: in included file (through builtin):
./extern-redecl-include.inc:3:12: note: previously declared as:
./extern-redecl-include.inc:3:12:    int extern [addressable] [toplevel] inc_and_file
 * check-error-end
 */
