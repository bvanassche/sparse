/*
 * A static definition following an extern inline trigger for a preamble inline
 * definition in the same TU must warn, while an extern inline trigger in TU1
 * must remain isolated from a static definition in TU2.
 */
extern inline int f_same_tu(void);
static int f_same_tu(void)
{
	return 2;
}

static int f_cross_tu_iso(void)
{
	return 2;
}

/*
 * A static declaration following a preamble C99 extern inline or gnu_inline
 * external definition must be diagnosed while a preamble extern inline
 * gnu_inline definition stays overridable and a preamble bare inline
 * definition stays isolated.
 */
static int f_pre_ext(int x)
{
	return x + 1;
}

static double f_pre_decl(int x);

static int f_pre_gi(int x)
{
	return x + 2;
}

static int f_pre_kgi(int x)
{
	return x + 3;
}

static int f_pre_bare(int x)
{
	return x + 4;
}

/*
 * check-name: extern-redecl-static-after-ext-inl-tu
 * check-command: sparse -std=gnu11 -Wno-decl -include ./extern-redecl-static-after-ext-inl-tu.inc ./extern-redecl-static-after-ext-inl-tu-tu1.inc $file
 *
 * check-error-start
extern-redecl-static-after-ext-inl-tu.c:7:12: warning: multiple definitions for function 'f_same_tu'
extern-redecl-static-after-ext-inl-tu.c: note: in included file (through builtin):
./extern-redecl-static-after-ext-inl-tu.inc:1:12:  the previous one is here
extern-redecl-static-after-ext-inl-tu.c:23:12: warning: multiple definitions for function 'f_pre_ext'
./extern-redecl-static-after-ext-inl-tu.inc:11:19:  the previous one is here
extern-redecl-static-after-ext-inl-tu.c:30:12: warning: multiple definitions for function 'f_pre_gi'
./extern-redecl-static-after-ext-inl-tu.inc:13:40:  the previous one is here
extern-redecl-static-after-ext-inl-tu.c:28:15: error: symbol 'f_pre_decl' redeclared with different type (different base types):
extern-redecl-static-after-ext-inl-tu.c:28:15:    double static [toplevel] f_pre_decl( ... )
./extern-redecl-static-after-ext-inl-tu.inc:12:19: note: previously declared as:
./extern-redecl-static-after-ext-inl-tu.inc:12:19:    int extern inline [signed] [toplevel] f_pre_decl( ... )
 * check-error-end
 */
