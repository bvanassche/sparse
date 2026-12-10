/*
 * The include chain of a diagnostic in a -include file must be shown in
 * each translation unit, such that the output of a multi-TU run equals the
 * concatenation of the output of single-TU runs.
 */
char v;

/*
 * check-name: include-note-multi-tu
 * check-command: sparse -Wno-decl -include ./include-note-multi-tu.inc ./include-note-multi-tu-tu1.inc ./include-note-multi-tu-tu2.inc $file
 *
 * check-error-start
./include-note-multi-tu-tu1.inc:1:6: error: symbol 'v' redeclared with different type (different type sizes):
./include-note-multi-tu-tu1.inc:1:6:    char [addressable] [toplevel] v
./include-note-multi-tu-tu1.inc: note: in included file (through builtin):
./include-note-multi-tu.inc:1:12: note: previously declared as:
./include-note-multi-tu.inc:1:12:    int extern [addressable] [toplevel] v
./include-note-multi-tu-tu2.inc:1:6: error: symbol 'v' redeclared with different type (different type sizes):
./include-note-multi-tu-tu2.inc:1:6:    char [addressable] [toplevel] v
./include-note-multi-tu-tu2.inc: note: in included file (through builtin):
./include-note-multi-tu.inc:1:12: note: previously declared as:
./include-note-multi-tu.inc:1:12:    int extern [addressable] [toplevel] v
include-note-multi-tu.c:6:6: error: symbol 'v' redeclared with different type (different type sizes):
include-note-multi-tu.c:6:6:    char [addressable] [toplevel] v
include-note-multi-tu.c: note: in included file (through builtin):
./include-note-multi-tu.inc:1:12: note: previously declared as:
./include-note-multi-tu.inc:1:12:    int extern [addressable] [toplevel] v
 * check-error-end
 */
