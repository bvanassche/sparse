/*
 * Non-preamble bare 'inline' function declarations must be rebound to
 * file_scope before check_declaration() so earlier translation units'
 * global_scope symbols do not cause duplicate warnings, spurious unused
 * body evaluation, cross-TU bitwise conflicts, attribute leakage, or false
 * multiple-definition warnings.
 */
typedef int __attribute__((bitwise)) bw_t;
typedef int fn_t(void);

inline int f_called(void);
static int call_f(void) { return f_called(); }
inline int f_called(void)
{
	int *p = 1;
	return 2;
}

inline int f_unused(void);
inline int f_unused(void)
{
	int *p = 1;
	return 2;
}

inline int f_comma1(void), f_comma2(void);
inline int f_comma1(void)
{
	int *p = 1;
	return 2;
}
inline int f_comma2(void)
{
	int *p = 1;
	return 2;
}

inline fn_t f_typedef;
inline int f_typedef(void)
{
	int *p = 1;
	return 2;
}

inline bw_t f_bw(void);
inline bw_t f_bw(void) { return (bw_t)0; }
void *bw_ref = f_bw;

inline void f_nr(void);
void (* __attribute__((noreturn)) nr_ptr)(void) = f_nr;

inline int f_static(void);
static int f_static(void) { return 2; }

/*
 * check-name: extern-redecl-inline-bare-multi-tu
 * check-command: sparse -Wno-decl ./extern-redecl-inline-bare-multi-tu.inc $file
 *
 * check-error-start
extern-redecl-inline-bare-multi-tu.c:50:51: warning: incorrect type in initializer (different modifiers)
extern-redecl-inline-bare-multi-tu.c:50:51:    expected void ( [noreturn] *[addressable] [toplevel] nr_ptr )( ... )
extern-redecl-inline-bare-multi-tu.c:50:51:    got void ( * )( ... )
extern-redecl-inline-bare-multi-tu.c:15:18: warning: incorrect type in initializer (different base types)
extern-redecl-inline-bare-multi-tu.c:15:18:    expected int *p
extern-redecl-inline-bare-multi-tu.c:15:18:    got int
 * check-error-end
 */
