/*
 * Preamble 'static' declarations give internal linkage to later bare 'inline',
 * plain, and 'extern' redeclarations in each translation unit (C11 6.2.2p4-p5):
 *  - bare 'inline' definitions across TUs do not set extern_def or emit false
 *    multiple-definition warnings,
 *  - trailing plain declarations after 'static inline' do not emit false
 *    multiple-definition warnings,
 *  - bare 'inline' forward declarations after preamble 'static' link cleanly
 *    with a later 'static' definition in the same TU,
 *  - 'static' + 'extern' in TU1 stays in file_scope and does not conflict with
 *    an unrelated external-linkage declaration in TU2,
 *  - genuine cross-TU external-linkage multiple definitions are still warned.
 */
inline int f_d5a(int x)
{
	return x + 2;
}

inline int f_v10(int x)
{
	return x + 2;
}
int f_v10(int x);

inline int f_d5b(int x);
int call_d5b(void)
{
	return f_d5b(1);
}
static int f_d5b(int x)
{
	return x + 3;
}

static int f_stat_def(int x)
{
	return x + 2;
}

extern double f_c5(double x);
double (*fp_c5_tu2)(double) = f_c5;

int f_ext_dup(int x)
{
	return x + 2;
}

/*
 * check-name: extern-redecl-include-static-multi-tu
 * check-command: sparse -std=gnu11 -Wno-decl -include ./extern-redecl-include-static-multi-tu.inc ./extern-redecl-include-static-multi-tu-tu1.inc $file
 *
 * check-error-start
extern-redecl-include-static-multi-tu.c:43:5: warning: multiple definitions for function 'f_ext_dup'
extern-redecl-include-static-multi-tu.c: note: in included file:
./extern-redecl-include-static-multi-tu-tu1.inc:22:5:  the previous one is here
 * check-error-end
 */
