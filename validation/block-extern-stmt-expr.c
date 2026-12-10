void fn(void)
{
	extern int x2[({ 1; })];
	extern float x2[2];
	extern int x3[unknown_id];
	(void)x2;
	(void)x3;
}

/*
 * check-name: block-extern-stmt-expr
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
block-extern-stmt-expr.c:5:23: error: undefined identifier 'unknown_id'
block-extern-stmt-expr.c:5:23: error: bad constant expression type
block-extern-stmt-expr.c:4:22: error: symbol 'x2' redeclared with different type (different base types):
block-extern-stmt-expr.c:4:22:    float extern [addressable] x2[2]
block-extern-stmt-expr.c:3:20: note: previously declared as:
block-extern-stmt-expr.c:3:20:    int extern x2[1]
 * check-error-end
 */
