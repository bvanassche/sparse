/*
 * A function that has been declared inline may be defined without
 * 'inline'. Calls that occur before the definition must not trigger a
 * "marked inline, but without a definition" error. This is e.g. what
 * kernel/sched/fair.c in the Linux kernel does if CONFIG_CFS_BANDWIDTH=n.
 */
static inline __attribute__((__always_inline__)) int fwd(int x);

int use_fwd(int x);
int use_fwd(int x)
{
	return fwd(x);
}

static int fwd(int x)
{
	return x + 1;
}

/* An inline function without a definition must still be reported. */
static inline int undef(int x);

int use_undef(int x);
int use_undef(int x)
{
	return undef(x);
}

/*
 * check-name: inline-declared-defined-noinline
 *
 * check-error-start
inline-declared-defined-noinline.c:21:24: error: marked inline, but without a definition
 * check-error-end
 */
