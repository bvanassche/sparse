/*
 * check-name: preamble-typedef-typeof-redecl-err
 * check-command: sparse -include preamble-typedef-typeof-redecl-err.inc $file
 *
 * check-error-start
command-line: note: in included file (through builtin):
preamble-typedef-typeof-redecl-err.inc:2:21: error: symbol 'td' redeclared with different type (different base types):
preamble-typedef-typeof-redecl-err.inc:2:21:    double [usertype] td
preamble-typedef-typeof-redecl-err.inc:1:19: note: previously declared as:
preamble-typedef-typeof-redecl-err.inc:1:19:    int [usertype] td
 * check-error-end
 */
