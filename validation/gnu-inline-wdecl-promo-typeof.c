/*
 * A bare inline gnu_inline redeclaration through typeof() promotes an extern
 * inline gnu_inline definition to an external definition like a
 * redeclaration with an explicit function declarator does.
 */
extern inline __attribute__((gnu_inline)) int promo_typeof(int x)
{
	return x + 1;
}
static int (*p_typeof)(int) = promo_typeof;
inline __attribute__((gnu_inline)) typeof(promo_typeof) promo_typeof;

extern inline __attribute__((gnu_inline)) int promo_typeof2(int x)
{
	return x + 2;
}
static int (*p_typeof2)(int) = promo_typeof2;
inline __attribute__((gnu_inline)) typeof(typeof(promo_typeof2)) promo_typeof2;

extern inline __attribute__((gnu_inline)) int promo_decl(int x)
{
	return x + 3;
}
static int (*p_decl)(int) = promo_decl;
inline __attribute__((gnu_inline)) int promo_decl(int x);

extern inline __attribute__((gnu_inline)) int promo_fp(int x)
{
	return x + 4;
}
static int (*p_fp_decl)(int) = promo_fp;
static int (*p_fp_helper)(int);
inline __attribute__((gnu_inline)) typeof(*p_fp_helper) promo_fp;

/*
 * check-name: gnu-inline-wdecl-promo-typeof
 * check-command: sparse -Wdecl $file
 *
 * check-error-start
gnu-inline-wdecl-promo-typeof.c:6:47: warning: symbol 'promo_typeof' was not declared. Should it be static?
gnu-inline-wdecl-promo-typeof.c:13:47: warning: symbol 'promo_typeof2' was not declared. Should it be static?
gnu-inline-wdecl-promo-typeof.c:20:47: warning: symbol 'promo_decl' was not declared. Should it be static?
gnu-inline-wdecl-promo-typeof.c:27:47: warning: symbol 'promo_fp' was not declared. Should it be static?
 * check-error-end
 */
