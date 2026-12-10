/*
 * An external-linkage 'extern inline' declaration followed by a call and a
 * later incompatible 'static' non-inline definition must still report
 * "marked inline, but without a definition". By contrast, when a 'static'
 * declaration precedes 'extern inline', the function has internal linkage
 * (C11 6.2.2p4) and the later 'static' definition satisfies it.
 */
extern inline int f1(int x);
int call_f1(void)
{
	return f1(1);
}
static int f1(int x)
{
	return x;
}

inline int f2(int x);
extern inline int f2(int x);
int call_f2(void)
{
	return f2(1);
}
static int f2(int x)
{
	return x;
}

extern int f3(int x);
extern inline int f3(int x);
int call_f3(void)
{
	return f3(1);
}
static int f3(int x)
{
	return x;
}

/* Valid C11 6.2.2p4: internal linkage from prior static declaration. */
static int fv1(int x);
extern inline int fv1(int x);
int call_fv1(void)
{
	return fv1(1);
}
static int fv1(int x)
{
	return x;
}

/* Valid: external linkage throughout. */
extern inline int fv2(int x);
int call_fv2(void)
{
	return fv2(1);
}
int fv2(int x)
{
	return x;
}

/*
 * check-name: inline-static-after-extern-inline
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
inline-static-after-extern-inline.c:13:14: error: marked inline, but without a definition
inline-static-after-extern-inline.c:24:14: error: marked inline, but without a definition
inline-static-after-extern-inline.c:35:14: error: marked inline, but without a definition
 * check-error-end
 */
