/*
 * Recursive inline calls inside __builtin_constant_p() or __builtin_safe_p()
 * must not queue dead out-of-line definitions that duplicate diagnostics.
 */
static inline int dead_leaf(void)
{
	void *p = 0;

	return p != (void *)0;
}

static inline int dead_wrap(int x)
{
	int (*fp)(void) = &dead_leaf;

	return x ? fp() : 0;
}

static inline int rec_warn(int x)
{
	void *p = 0;

	return x > 0 ? rec_warn(x - 1) : (p != (void *)0);
}

static inline int rec_safe_warn(int x)
{
	void *p = 0;

	return x > 0 ? rec_safe_warn(x - 1) : (p != (void *)0);
}

int foo(int x)
{
	return __builtin_constant_p(dead_wrap(x)) +
	       __builtin_constant_p(rec_warn(x)) +
	       __builtin_safe_p(rec_safe_warn(x));
}

/*
 * check-name: inline-uneval-no-dup-warn
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
inline-uneval-no-dup-warn.c:21:19: warning: Using plain integer as NULL pointer
inline-uneval-no-dup-warn.c:28:19: warning: Using plain integer as NULL pointer
 * check-error-end
 */
