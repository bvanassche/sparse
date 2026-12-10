/*
 * An extern inline gnu_inline definition promoted to an external definition
 * by a bare inline gnu_inline redeclaration through typeof() or a nested
 * typeof() must be emitted like one promoted by a redeclaration with an
 * explicit function declarator, even if it is not called.
 */
extern inline __attribute__((gnu_inline)) int promo_typeof(int x)
{
	return x + 1;
}
inline __attribute__((gnu_inline)) typeof(promo_typeof) promo_typeof;

extern inline __attribute__((gnu_inline)) int promo_typeof2(int x)
{
	return x + 2;
}
inline __attribute__((gnu_inline)) typeof(typeof(promo_typeof2)) promo_typeof2;

extern inline __attribute__((gnu_inline)) int promo_decl(int x)
{
	return x + 3;
}
inline __attribute__((gnu_inline)) int promo_decl(int x);

/*
 * check-name: gnu-inline-promoted-typeof
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^promo_typeof:$
 * check-output-contains: ^promo_typeof2:$
 * check-output-contains: ^promo_decl:$
 */
