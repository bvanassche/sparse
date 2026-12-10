/*
 * C99/C11 6.7.4p7: emitting an external definition for a preamble bare-inline
 * function via a non-inline file-scope declaration in two TUs must warn once
 * for multiple definitions, while same-TU duplicates, caller-only TUs,
 * block-scope externs, and static inline remain clean.
 */
extern int f_ext(void);
extern int f_ext(void);

int f_plain(void);

int f_def(void)
{
	return 30;
}

int tu2_use(void)
{
	return f_use();
}

void tu2_blk(void)
{
	extern int f_blk(void);
	extern inline int f_ext_inl_blk(void);
	(void)f_blk;
	(void)f_ext_inl_blk;
}

extern inline int f_ext_inl(void);
extern inline int f_ext_inl(void);

int tu2_static_user(void)
{
	return f_static();
}

/*
 * check-name: extern-redecl-include-bare-inline-ext
 * check-command: sparse -std=gnu11 -Wno-decl -include ./extern-redecl-include-bare-inline-ext.inc ./extern-redecl-include-bare-inline-ext-tu1.inc $file
 *
 * check-error-start
extern-redecl-include-bare-inline-ext.c:7:12: warning: multiple definitions for function 'f_ext'
extern-redecl-include-bare-inline-ext.c: note: in included file:
./extern-redecl-include-bare-inline-ext-tu1.inc:2:12:  the previous one is here
extern-redecl-include-bare-inline-ext.c:10:5: warning: multiple definitions for function 'f_plain'
./extern-redecl-include-bare-inline-ext-tu1.inc:5:12:  the previous one is here
extern-redecl-include-bare-inline-ext.c:12:5: warning: multiple definitions for function 'f_def'
extern-redecl-include-bare-inline-ext.c: note: in included file (through builtin):
./extern-redecl-include-bare-inline-ext.inc:3:12:  the previous one is here
extern-redecl-include-bare-inline-ext.c:30:19: warning: multiple definitions for function 'f_ext_inl'
extern-redecl-include-bare-inline-ext.c: note: in included file:
./extern-redecl-include-bare-inline-ext-tu1.inc:10:19:  the previous one is here
 * check-error-end
 */
