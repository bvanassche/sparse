#define __cleanup(f) __attribute__((cleanup(f)))

extern int new_trylock(void) __attribute__((context(0, -1)));
static void free_ptr(void **p) { (void)p; }

static inline void free_inline(void **p)
{
	if (*p)
		free_ptr(p);
}

static int good_multi_ret(void) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_inline) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	(void)b1;
	(void)b2;
	return new_trylock();
}

static int good_multi_bool_ret(void) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_inline) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	(void)b1;
	(void)b2;
	return !!new_trylock();
}

static int bad_multi_ret(void) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_inline) = (void *)0;
	(void)buf;
	return !new_trylock();
}

static int bad_nested_multi_ret(void) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_inline) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	(void)b1;
	(void)b2;
	return !new_trylock();
}

static int bad_multi_ternary(void) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_inline) = (void *)0;
	(void)buf;
	return new_trylock() ? 0 : 1;
}

/*
 * check-name: cleanup-cond-context-ret-multi
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-multi.c:34:28: warning: context imbalance in 'bad_multi_ret' - wrong count at exit
cleanup-cond-context-ret-multi.c:43:28: warning: context imbalance in 'bad_nested_multi_ret' - wrong count at exit
cleanup-cond-context-ret-multi.c:50:27: warning: context imbalance in 'bad_multi_ternary' - wrong count at exit
 * check-error-end
 */
