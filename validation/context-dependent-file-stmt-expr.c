extern int xf1[({ 1; })];
extern float xf1[2];

/*
 * check-name: context-dependent-file-stmt-expr
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
context-dependent-file-stmt-expr.c:2:14: error: symbol 'xf1' redeclared with different type (different base types):
context-dependent-file-stmt-expr.c:2:14:    float extern [addressable] [toplevel] xf1[2]
context-dependent-file-stmt-expr.c:1:12: note: previously declared as:
context-dependent-file-stmt-expr.c:1:12:    int extern [addressable] [toplevel] xf1[1]
 * check-error-end
 */
