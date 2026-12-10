/*
 * Conflicting non-static and static declarations in a -include preamble must
 * still be linked and diagnosed.
 */
static int dummy(void)
{
	return 0;
}

/*
 * check-name: extern-redecl-include-static-conflict
 * check-command: sparse -Wno-decl -include ./extern-redecl-include-static-conflict.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
./extern-redecl-include-static-conflict.inc:8:12: warning: multiple definitions for function 'fn_def'
./extern-redecl-include-static-conflict.inc:4:5:  the previous one is here
./extern-redecl-include-static-conflict.inc:2:12: error: symbol 'x_init' has multiple initializers (originally initialized at ./extern-redecl-include-static-conflict.inc:1)
./extern-redecl-include-static-conflict.inc:14:15: error: symbol 'x_type' redeclared with different type (different base types):
./extern-redecl-include-static-conflict.inc:14:15:    double static [toplevel] x_type
./extern-redecl-include-static-conflict.inc:13:5: note: previously declared as:
./extern-redecl-include-static-conflict.inc:13:5:    int [addressable] [toplevel] x_type
./extern-redecl-include-static-conflict.inc:17:15: error: symbol 'fn_type' redeclared with different type (different base types):
./extern-redecl-include-static-conflict.inc:17:15:    double static [toplevel] fn_type( ... )
./extern-redecl-include-static-conflict.inc:16:5: note: previously declared as:
./extern-redecl-include-static-conflict.inc:16:5:    int extern [addressable] [signed] [toplevel] fn_type( ... )
 * check-error-end
 */
