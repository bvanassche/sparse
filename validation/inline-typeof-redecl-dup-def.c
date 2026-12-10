/*
 * A bare inline redeclaration through typeof() in a translation unit between
 * two external definitions of the same function in other translation units
 * must not hide that these definitions conflict.
 */
inline int dup_f(int x)
{
	return x + 1;
}

inline typeof(dup_f) dup_f;

/*
 * check-name: inline-typeof-redecl-dup-def
 * check-command: sparse -Wno-decl ./inline-typeof-redecl-dup-def-tu1.inc $file ./inline-typeof-redecl-dup-def-tu3.inc
 *
 * check-error-start
./inline-typeof-redecl-dup-def-tu3.inc:1:5: warning: multiple definitions for function 'dup_f'
./inline-typeof-redecl-dup-def-tu3.inc: note: in included file:
./inline-typeof-redecl-dup-def-tu1.inc:1:5:  the previous one is here
 * check-error-end
 */
