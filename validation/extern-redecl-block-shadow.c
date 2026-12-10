/*
 * A file-scope declaration in an earlier translation unit must not trigger
 * -Wshadow warnings for block-scope extern declarations (or locals) in a later
 * translation unit, while genuine shadowing within the same translation unit
 * must still be reported.
 */
void f(void)
{
	extern int tu1_shared;
	extern int inc_shared;

	(void)tu1_shared;
	(void)inc_shared;
}

void f_local(void)
{
	int tu1_shared = 0;
	int inc_shared = 0;

	(void)tu1_shared;
	(void)inc_shared;
}

int same_tu_global;

void g(void)
{
	int same_tu_global = 0;

	(void)same_tu_global;
}

/*
 * check-name: extern-redecl-block-shadow
 * check-command: sparse -Wshadow -Wno-decl -include ./extern-redecl-block-shadow.inc ./extern-redecl-block-shadow-tu1.inc $file
 *
 * check-error-start
extern-redecl-block-shadow.c:19:13: warning: symbol 'inc_shared' shadows an earlier one
extern-redecl-block-shadow.c: note: in included file (through builtin):
./extern-redecl-block-shadow.inc:1:12: originally declared here
extern-redecl-block-shadow.c:29:13: warning: symbol 'same_tu_global' shadows an earlier one
extern-redecl-block-shadow.c:25:5: originally declared here
 * check-error-end
 */
