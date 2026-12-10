/*
 * Bare inline declarations and definitions, as well as file-scope extern
 * declarations linked to an in-TU extern inline definition, must stay in
 * file_scope so they neither leak MOD_INLINE to later translation units
 * (causing false "marked inline, but without a definition" errors) nor mask
 * earlier-TU non-inline definitions from duplicate-definition checks.
 */
int call_in_tu3(void)
{
	return bare_def(3) + bare_proto(4);
}

int dup_ei(int x)
{
	return x + 3;
}

int dup_bare(int x)
{
	return x + 3;
}

/*
 * check-name: extern-redecl-inline-multi-tu
 * check-command: sparse -Wno-decl -include ./extern-redecl-inline-multi-tu-inc.inc ./extern-redecl-inline-multi-tu-tu1.inc ./extern-redecl-inline-multi-tu-tu2.inc $file
 *
 * check-error-start
extern-redecl-inline-multi-tu.c:13:5: warning: multiple definitions for function 'dup_ei'
extern-redecl-inline-multi-tu.c: note: in included file:
./extern-redecl-inline-multi-tu-tu1.inc:8:5:  the previous one is here
extern-redecl-inline-multi-tu.c:18:5: warning: multiple definitions for function 'dup_bare'
./extern-redecl-inline-multi-tu-tu1.inc:13:5:  the previous one is here
 * check-error-end
 */
