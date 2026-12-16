#define __cleanup(f) __attribute__((cleanup(f)))

extern int new_trylock(void) __attribute__((context(0, -1)));
static void free_ptr(void **p) { (void)p; }

static inline void free_inline(void **p)
{
	if (*p)
		free_ptr(p);
}

static int good_phi_cond(int c) __attribute__((context(0, -1)))
{
	void *r __cleanup(free_inline) = (void *)0;
	if (c)
		r = new_trylock() ? (void *)1 : (void *)0;
	return r != (void *)0;
}

static int good_phi_cond_2arm(int c) __attribute__((context(0, -1)))
{
	void *r __cleanup(free_inline);
	if (c)
		r = new_trylock() ? (void *)1 : (void *)0;
	else
		r = (void *)0;
	return r != (void *)0;
}

static int good_ternary_cond(int c) __attribute__((context(0, -1)))
{
	void *r __cleanup(free_inline) =
		c ? (new_trylock() ? (void *)1 : (void *)0) : (void *)0;
	return r != (void *)0;
}

static int good_phi_multi_cleanup(int c) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_inline) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	void *b3 __cleanup(free_inline) = (void *)0;
	void *r __cleanup(free_inline) = (void *)0;
	(void)b1; (void)b2; (void)b3;
	if (c)
		r = new_trylock() ? (void *)1 : (void *)0;
	return r != (void *)0;
}

static int bad_phi_1arm(int c) __attribute__((context(0, -1)))
{
	void *r __cleanup(free_inline) = (void *)0;
	if (c)
		r = !new_trylock() ? (void *)1 : (void *)0;
	return r != (void *)0;
}

static int bad_phi_2arm(int c) __attribute__((context(0, -1)))
{
	void *r __cleanup(free_inline);
	if (c)
		r = !new_trylock() ? (void *)1 : (void *)0;
	else
		r = (void *)0;
	return r != (void *)0;
}

static int bad_ternary(int c) __attribute__((context(0, -1)))
{
	void *r __cleanup(free_inline) =
		c ? (!new_trylock() ? (void *)1 : (void *)0) : (void *)0;
	return r != (void *)0;
}

/*
 * check-name: cleanup-cond-context-ret-phi-merge
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-phi-merge.c:53:33: warning: context imbalance in 'bad_phi_1arm' - wrong count at exit
cleanup-cond-context-ret-phi-merge.c:61:33: warning: context imbalance in 'bad_phi_2arm' - wrong count at exit
cleanup-cond-context-ret-phi-merge.c:70:34: warning: context imbalance in 'bad_ternary' - wrong count at exit
 * check-error-end
 */
