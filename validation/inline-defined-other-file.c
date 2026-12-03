/*
 * A definition without 'inline' in an earlier translation unit is not a
 * definition of an inline function that is declared in this translation
 * unit.
 */
inline int f(int x);

int use_f(int x);
int use_f(int x)
{
	return f(x);
}

/*
 * check-name: inline-defined-other-file
 * check-command: sparse ./inline-defined-other-file.inc $file
 *
 * check-error-start
inline-defined-other-file.c:11:17: error: marked inline, but without a definition
 * check-error-end
 */
