/*
 * An extern inline __attribute__((gnu_inline)) function definition that is
 * later promoted to an external definition by a bare inline gnu_inline
 * declaration emits an externally visible symbol and must still trigger
 * -Wdecl when evaluated without a prior declaration.
 */
extern inline __attribute__((gnu_inline)) int gnu_inline_unpromoted(void)
{
	return 1;
}
static int (*p_unpromo)(void) = gnu_inline_unpromoted;

extern inline __attribute__((gnu_inline)) int gnu_inline_promoted(void)
{
	return 2;
}
static int (*p_promo)(void) = gnu_inline_promoted;
inline __attribute__((gnu_inline)) int gnu_inline_promoted(void);

/*
 * check-name: gnu-inline-wdecl-promo
 * check-command: sparse -Wdecl $file
 *
 * check-error-start
gnu-inline-wdecl-promo.c:13:47: warning: symbol 'gnu_inline_promoted' was not declared. Should it be static?
 * check-error-end
 */
