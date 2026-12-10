/*
 * A block-scope extern function declaration in a -include preamble must not
 * leak a TU-local extern inline definition across translation units, must
 * not rebind preamble file-scope declarations into a TU's file_scope, and
 * must still warn on duplicate non-inline definitions.
 */
int foo_blk(void)
{
	return 3;
}

int bar_bf(void)
{
	return 3;
}

int baz_fb(void)
{
	return 3;
}

extern inline __attribute__((gnu_inline)) int qux_df(void)
{
	return 3;
}

int dup_ni(void)
{
	return 3;
}

int dup_self(void)
{
	return 3;
}

/*
 * check-name: extern-redecl-block-include-inline
 * check-command: sparse -Wno-decl -include ./extern-redecl-block-include-inline.inc ./extern-redecl-block-include-inline-tu1.inc ./extern-redecl-block-include-inline-tu2.inc $file
 *
 * check-error-start
extern-redecl-block-include-inline.c:27:5: warning: multiple definitions for function 'dup_ni'
extern-redecl-block-include-inline.c: note: in included file:
./extern-redecl-block-include-inline-tu1.inc:21:5:  the previous one is here
extern-redecl-block-include-inline.c:32:5: warning: multiple definitions for function 'dup_self'
./extern-redecl-block-include-inline-tu1.inc:26:5:  the previous one is here
 * check-error-end
 */
