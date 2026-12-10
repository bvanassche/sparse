/*
 * Bare inline __attribute__((gnu_inline)) emits an external definition and
 * must be checked across translation units for multiple definitions, while
 * extern inline __attribute__((gnu_inline)) remains inline-only even when
 * paired with an extern prototype.
 */
inline __attribute__((gnu_inline)) int gi_dup(void)
{
	return 2;
}

int gi_vs_norm(void)
{
	return 2;
}

inline __attribute__((gnu_inline)) int norm_vs_gi(void)
{
	return 2;
}

inline __attribute__((gnu_inline)) double gi_type(void)
{
	return 2.0;
}

extern inline __attribute__((gnu_inline)) int gi_ok_both(void)
{
	return 2;
}

int gi_ok_ext_after(void)
{
	return 2;
}

int gi_ok_ext_before(void)
{
	return 2;
}

int gi_split_before(void)
{
	return 2;
}

int gi_split_after(void)
{
	return 2;
}

inline __attribute__((gnu_inline)) int gi_split_before_rev(void);
extern inline __attribute__((gnu_inline)) int gi_split_before_rev(void)
{
	return 2;
}

extern inline __attribute__((gnu_inline)) int gi_split_after_rev(void)
{
	return 2;
}
inline __attribute__((gnu_inline)) int gi_split_after_rev(void);

int gi_decl_bare_def(void)
{
	return 2;
}

inline int gi_no_inherit(void)
{
	return 2;
}

/*
 * check-name: extern-redecl-gnu-inline-multi-tu
 * check-command: sparse -std=gnu11 -Wno-decl ./extern-redecl-gnu-inline-multi-tu-tu1.inc $file
 *
 * check-error-start
extern-redecl-gnu-inline-multi-tu.c:7:40: warning: multiple definitions for function 'gi_dup'
extern-redecl-gnu-inline-multi-tu.c: note: in included file:
./extern-redecl-gnu-inline-multi-tu-tu1.inc:1:40:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:12:5: warning: multiple definitions for function 'gi_vs_norm'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:6:40:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:17:40: warning: multiple definitions for function 'norm_vs_gi'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:11:5:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:22:43: warning: multiple definitions for function 'gi_type'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:16:40:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:42:5: warning: multiple definitions for function 'gi_split_before'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:41:47:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:47:5: warning: multiple definitions for function 'gi_split_after'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:46:47:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:53:47: warning: multiple definitions for function 'gi_split_before_rev'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:52:5:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:58:47: warning: multiple definitions for function 'gi_split_after_rev'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:57:5:  the previous one is here
extern-redecl-gnu-inline-multi-tu.c:64:5: warning: multiple definitions for function 'gi_decl_bare_def'
./extern-redecl-gnu-inline-multi-tu-tu1.inc:63:12:  the previous one is here
 * check-error-end
 */
