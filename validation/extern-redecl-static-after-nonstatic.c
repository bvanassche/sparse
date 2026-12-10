/*
 * A static definition following a bare inline declaration must not attach its
 * body to the earlier external-linkage inline declaration, while static
 * followed by bare inline remains valid (C11 6.2.2p5).
 */
inline int f_inl(int x);
int call_inl(void);
int call_inl(void)
{
	return f_inl(1);
}
static int f_inl(int x)
{
	return x;
}

/* Valid: static first, then bare inline. */
static inline int f_ok1(int x);
int call_ok1(void);
int call_ok1(void)
{
	return f_ok1(1);
}
inline int f_ok1(int x)
{
	return x;
}

static int f_ok2(int x);
inline int f_ok2(int x);
static int f_ok2(int x)
{
	return x;
}

/* Explicit extern inline followed by static must still report conflicts. */
extern inline int f_ext1(int x)
{
	return x;
}
static int f_ext1(int x)
{
	return x + 1;
}

extern inline int f_ext2(int x);
static double f_ext2(int x);

extern inline int f_ext3(int x)
{
	return x;
}
static double f_ext3(int x);

/*
 * Bare inline definition promoted by an extern inline declaration followed by
 * static in the same TU must still report multiple-definition and type errors.
 */
inline int f_promo1(void)
{
	return 1;
}
extern inline int f_promo1(void);
static int f_promo1(void)
{
	return 2;
}

inline int f_promo2(void)
{
	return 1;
}
extern inline int f_promo2(void);
static double f_promo2(void);

inline __attribute__((gnu_inline)) int f_gi_stat(void)
{
	return 1;
}
static int f_gi_stat(void)
{
	return 2;
}

/*
 * check-name: extern-redecl-static-after-nonstatic
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
extern-redecl-static-after-nonstatic.c:41:12: warning: multiple definitions for function 'f_ext1'
extern-redecl-static-after-nonstatic.c:37:19:  the previous one is here
extern-redecl-static-after-nonstatic.c:64:12: warning: multiple definitions for function 'f_promo1'
extern-redecl-static-after-nonstatic.c:59:12:  the previous one is here
extern-redecl-static-after-nonstatic.c:80:12: warning: multiple definitions for function 'f_gi_stat'
extern-redecl-static-after-nonstatic.c:76:40:  the previous one is here
extern-redecl-static-after-nonstatic.c:47:15: error: symbol 'f_ext2' redeclared with different type (different base types):
extern-redecl-static-after-nonstatic.c:47:15:    double static [toplevel] f_ext2( ... )
extern-redecl-static-after-nonstatic.c:46:19: note: previously declared as:
extern-redecl-static-after-nonstatic.c:46:19:    int extern inline [signed] [toplevel] f_ext2( ... )
extern-redecl-static-after-nonstatic.c:53:15: error: symbol 'f_ext3' redeclared with different type (different base types):
extern-redecl-static-after-nonstatic.c:53:15:    double static [toplevel] f_ext3( ... )
extern-redecl-static-after-nonstatic.c:49:19: note: previously declared as:
extern-redecl-static-after-nonstatic.c:49:19:    int extern inline [signed] [toplevel] f_ext3( ... )
extern-redecl-static-after-nonstatic.c:74:15: error: symbol 'f_promo2' redeclared with different type (different base types):
extern-redecl-static-after-nonstatic.c:74:15:    double static [toplevel] f_promo2( ... )
extern-redecl-static-after-nonstatic.c:73:19: note: previously declared as:
extern-redecl-static-after-nonstatic.c:73:19:    int extern inline [signed] [toplevel] f_promo2( ... )
extern-redecl-static-after-nonstatic.c:6:17: error: marked inline, but without a definition
 * check-error-end
 */
