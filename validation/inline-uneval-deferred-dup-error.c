/*
 * Probing foo_clash() inside __builtin_constant_p() while
 * unevaluated_expr_depth > 0 must not set deferred_dup_done or clear
 * deferred_typeof_check on the inline template before deferred duplicate
 * checking runs.
 */
extern int clash(int);

static inline int (*get_d(void))(double)
{
	return 0;
}

static inline int foo_clash(void)
{
	typeof(*get_d()) clash;

	(void)clash;
	return 1;
}

_Static_assert(__builtin_constant_p(foo_clash()) >= 0, "probe inline");

/*
 * check-name: inline-uneval-deferred-dup-error
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
inline-uneval-deferred-dup-error.c:16:26: error: symbol 'clash' redeclared with different type (incompatible argument 1 (different base types)):
inline-uneval-deferred-dup-error.c:16:26:    int extern [signed] clash( ... )
inline-uneval-deferred-dup-error.c:7:12: note: previously declared as:
inline-uneval-deferred-dup-error.c:7:12:    int extern [addressable] [signed] [toplevel] clash( ... )
 * check-error-end
 */
