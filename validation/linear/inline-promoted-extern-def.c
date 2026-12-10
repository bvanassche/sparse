/*
 * Verify inline function definitions promoted to external definitions under
 * C99/C11 6.7.4p7 or GNU gnu_inline are evaluated and emitted in test-linearize
 * even when called through a non-inline extern declaration or uncalled.
 */

extern int pre_rec(int x);
int call_pre_rec(int x)
{
	return pre_rec(x);
}

extern int pre_nocall(int x);

inline int tu_rec(int x)
{
	return x > 0 ? tu_rec(x - 1) + 1 : 0;
}
extern int tu_rec(int x);
int call_tu_rec(int x)
{
	return tu_rec(x);
}

inline int tu_nonrec(int x)
{
	return x + 20;
}
extern int tu_nonrec(int x);
int call_tu_nonrec(int x)
{
	return tu_nonrec(x);
}

extern int tu_decl_first(int x);
inline int tu_decl_first(int x)
{
	return x + 30;
}

inline __attribute__((gnu_inline)) int tu_gnu_inline(int x)
{
	return x + 40;
}

/*
 * check-name: inline-promoted-extern-def
 * check-command: test-linearize -Wno-decl -include ./linear/inline-promoted-extern-def.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^pre_rec:$
 * check-output-contains: ^pre_nocall:$
 * check-output-contains: ^pre_prom:$
 * check-output-contains: ^pre_prom_after:$
 * check-output-contains: ^pre_gnu:$
 * check-output-contains: ^tu_rec:$
 * check-output-contains: ^tu_nonrec:$
 * check-output-contains: ^tu_decl_first:$
 * check-output-contains: ^tu_gnu_inline:$
 */
