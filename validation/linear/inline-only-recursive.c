/*
 * Inline-only non-static definitions (unpromoted C99 inline and unpromoted
 * extern inline __attribute__((gnu_inline))) must not be emitted out-of-line
 * during expansion, whereas static inline and promoted/external inline
 * definitions must still be emitted when called recursively.
 */
inline int c99_rec(int n)
{
	return n > 0 ? c99_rec(n - 1) : 1;
}

extern inline __attribute__((gnu_inline)) int gi_rec(int n)
{
	return n > 0 ? gi_rec(n - 1) : 2;
}

static inline int srec(int n)
{
	return n > 0 ? srec(n - 1) + 1 : 0;
}

extern int c99_promo(int n);
inline int c99_promo(int n)
{
	return n > 0 ? c99_promo(n - 1) + 2 : 0;
}

extern inline __attribute__((gnu_inline)) int gi_promo(int n)
{
	return n > 0 ? gi_promo(n - 1) + 3 : 0;
}
inline __attribute__((gnu_inline)) int gi_promo(int n);

inline __attribute__((gnu_inline)) int gi_bare(int n)
{
	return n > 0 ? gi_bare(n - 1) + 4 : 0;
}

/* Same-TU gnu_inline + external def must emit grec only once. */
extern inline __attribute__((gnu_inline)) int grec(int n)
{
	return n > 0 ? grec(n - 1) : 1;
}

int use(int n)
{
	return c99_rec(n) + gi_rec(n) + srec(n) + c99_promo(n) +
	       gi_promo(n) + gi_bare(n) + grec(n);
}

int grec(int n)
{
	return n * 2;
}

/*
 * check-name: inline-only-recursive
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-excludes: ^c99_rec:$
 * check-output-excludes: ^gi_rec:$
 * check-output-contains: ^srec:$
 * check-output-contains: ^c99_promo:$
 * check-output-contains: ^gi_promo:$
 * check-output-contains: ^gi_bare:$
 * check-output-pattern(1): ^grec:$
 *
 * check-error-start
linear/inline-only-recursive.c:51:5: warning: multiple definitions for function 'grec'
linear/inline-only-recursive.c:40:47:  the previous one is here
 * check-error-end
 */
