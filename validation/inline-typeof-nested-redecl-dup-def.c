/*
 * Like inline-typeof-redecl-dup-def.c but with a nested typeof(type-name)
 * whose examination is deferred until evaluation.
 */
inline int dup_f(int x)
{
	return x + 1;
}

inline typeof(typeof(dup_f)) dup_f;

/*
 * check-name: inline-typeof-nested-redecl-dup-def
 * check-command: sparse -Wno-decl ./inline-typeof-redecl-dup-def-tu1.inc $file ./inline-typeof-redecl-dup-def-tu3.inc
 *
 * check-error-start
./inline-typeof-redecl-dup-def-tu3.inc:1:5: warning: multiple definitions for function 'dup_f'
./inline-typeof-redecl-dup-def-tu3.inc: note: in included file:
./inline-typeof-redecl-dup-def-tu1.inc:1:5:  the previous one is here
 * check-error-end
 */
