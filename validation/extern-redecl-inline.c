/*
 * The body of an inline function that has been redeclared after its
 * definition is evaluated, also if that function is not called.
 */
static inline int redeclared(int x)
{
	return x + undeclared;
}
static inline int redeclared(int x);

static inline int not_redeclared(int x)
{
	return x + undeclared;
}

/*
 * check-name: extern-redecl-inline
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
extern-redecl-inline.c:7:20: error: undefined identifier 'undeclared'
 * check-error-end
 */
