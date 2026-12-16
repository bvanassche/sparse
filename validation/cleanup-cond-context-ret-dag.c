#define __cleanup(f) __attribute__((cleanup(f)))

extern int new_trylock(void) __attribute__((context(0, -1)));
static void free_ptr(void **p) { (void)p; }

static inline void free_inline(void **p)
{
	if (*p)
		free_ptr(p);
}

static int good_4vars(void) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_inline) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	void *b3 __cleanup(free_inline) = (void *)0;
	void *b4 __cleanup(free_inline) = (void *)0;
	(void)b1;
	(void)b2;
	(void)b3;
	(void)b4;
	return new_trylock();
}

static int good_12vars(void) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_inline) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	void *b3 __cleanup(free_inline) = (void *)0;
	void *b4 __cleanup(free_inline) = (void *)0;
	void *b5 __cleanup(free_inline) = (void *)0;
	void *b6 __cleanup(free_inline) = (void *)0;
	void *b7 __cleanup(free_inline) = (void *)0;
	void *b8 __cleanup(free_inline) = (void *)0;
	void *b9 __cleanup(free_inline) = (void *)0;
	void *b10 __cleanup(free_inline) = (void *)0;
	void *b11 __cleanup(free_inline) = (void *)0;
	void *b12 __cleanup(free_inline) = (void *)0;
	(void)b1; (void)b2; (void)b3; (void)b4;
	(void)b5; (void)b6; (void)b7; (void)b8;
	(void)b9; (void)b10; (void)b11; (void)b12;
	return new_trylock();
}

static int bad_4vars_inverted(void) __attribute__((context(0, -1)))
{
	void *b1 __cleanup(free_inline) = (void *)0;
	void *b2 __cleanup(free_inline) = (void *)0;
	void *b3 __cleanup(free_inline) = (void *)0;
	void *b4 __cleanup(free_inline) = (void *)0;
	(void)b1;
	(void)b2;
	(void)b3;
	(void)b4;
	return !new_trylock();
}

/*
 * check-name: cleanup-cond-context-ret-dag
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
cleanup-cond-context-ret-dag.c:55:28: warning: context imbalance in 'bad_4vars_inverted' - wrong count at exit
 * check-error-end
 */
