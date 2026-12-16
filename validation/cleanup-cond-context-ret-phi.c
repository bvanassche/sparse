#define __cleanup(f) __attribute__((cleanup(f)))

extern int new_trylock(void) __attribute__((context(0, -1)));
static void free_ptr(void **p) { (void)p; }

static inline void free_inline(void **p)
{
	if (*p)
		free_ptr(p);
}

static int good_multi_ret_cleanup(int c) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_inline) = (void *)0;
	(void)buf;
	if (c) {
		if (new_trylock())
			return 1;
		return 0;
	}
	return 0;
}

static int good_multi_ret_neg(int c) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_inline) = (void *)0;
	(void)buf;
	if (c)
		return !!new_trylock();
	return 0;
}

static int bad_inline_cleanup(int c) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_inline) = (void *)0;
	(void)buf;
	if (c) {
		if (new_trylock())
			return 0;
		return 1;
	}
	return 0;
}

static int bad_multi_ret_neg_inline(int c) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_inline) = (void *)0;
	(void)buf;
	if (c)
		return !new_trylock();
	return 0;
}

static int bad_no_cleanup_nonctx_arm(int c) __attribute__((context(0, -1)))
{
	if (c) {
		if (new_trylock())
			return 1;
		return 1;
	}
	return 0;
}

static int bad_single_cleanup_nonctx_arm(int c) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_ptr) = (void *)0;
	(void)buf;
	if (c) {
		if (new_trylock())
			return 1;
		return 1;
	}
	return 0;
}

/*
 * check-name: cleanup-cond-context-ret-phi
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-phi.c:38:32: warning: context imbalance in 'bad_inline_cleanup' - wrong count at exit
cleanup-cond-context-ret-phi.c:50:36: warning: context imbalance in 'bad_multi_ret_neg_inline' - wrong count at exit
cleanup-cond-context-ret-phi.c:57:17: warning: context imbalance in 'bad_no_cleanup_nonctx_arm' - wrong count at exit
cleanup-cond-context-ret-phi.c:69:17: warning: context imbalance in 'bad_single_cleanup_nonctx_arm' - wrong count at exit
 * check-error-end
 */
