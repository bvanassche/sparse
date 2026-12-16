#define __cleanup(f) __attribute__((cleanup(f)))

extern int new_trylock(void) __attribute__((context(0, -1)));
extern void side_call(void);
static void free_ptr(void **p) { (void)p; }

static inline void free_inline(void **p)
{
	if (*p)
		free_ptr(p);
}

static void lock_void(void) __attribute__((context(0, 1)))
{
	__context__(1);
}

static void unlock_var(int *p) __attribute__((context(1, 0)))
{
	(void)p;
	__context__(-1);
}

static int new_free_ret(void) __attribute__((context(0, -1)))
{
	void *buf __cleanup(free_ptr) = (void *)0;
	(void)buf;
	return new_trylock();
}

static int new_nested_ret(void) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_ptr) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	(void)b1;
	(void)b2;
	return new_trylock();
}

static int new_unlock_ret(int cond)
{
	int g __cleanup(unlock_var) = 0;
	(void)g;
	lock_void();
	if (cond)
		return 1;
	return 0;
}

static int bad_pre_ret_side_effect(int c)
{
	if (c)
		__context__(1);
	side_call();
	return c;
}

static int bad_missing_cond_ret(void)
{
	void *buf __cleanup(free_ptr) = (void *)0;
	(void)buf;
	return new_trylock();
}

static int block_fallthrough_ret_good(void) __attribute__((context(0, -1)))
{
	int r = 0;

	{
		void *buf __cleanup(free_inline) = (void *)0;
		(void)buf;
		r = new_trylock();
	}
	return r;
}

static int inner_scope_cleanup_bad(int n)
{
	lock_void();
	for (int i = 0; i < n; i++) {
		int g __cleanup(unlock_var) = 0;
		(void)g;
		if (i == 1)
			break;
	}
	{
		int g2 __cleanup(unlock_var) = 0;
		(void)g2;
		return 0;
	}
}

/*
 * check-name: cleanup-cond-context-ret
 * check-command: sparse -std=gnu11 -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret.c:54:9: warning: context imbalance in 'bad_pre_ret_side_effect' - wrong count at exit
cleanup-cond-context-ret.c:62:27: warning: context imbalance in 'bad_missing_cond_ret' - wrong count at exit
cleanup-cond-context-ret.c:87:17: warning: context imbalance in 'inner_scope_cleanup_bad' - unexpected unlock
 * check-error-end
 */
