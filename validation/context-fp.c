extern float trylock_f(void) __attribute__((context(0, -1)));
extern double trylock_d(void) __attribute__((context(0, -1)));
extern _Float128 trylock_q(void) __attribute__((context(0, -1)));
extern void unlock(void) __attribute__((context(1, 0)));

void bal_f(void)
{
	if (trylock_f())
		unlock();
}

void bal_d(void)
{
	if (trylock_d())
		unlock();
}

void bal_d_var(void)
{
	double r = trylock_d();
	if (r)
		unlock();
}

void bal_q(void)
{
	if (trylock_q())
		unlock();
}

double wrap_d(void) __attribute__((context(0, -1)))
{
	return trylock_d();
}

void unbal_d(void)
{
	trylock_d();
	unlock();
}

/*
 * check-name: context-fp
 * check-command: sparse -Wcontext -Wno-decl $file
 *
 * check-error-start
context-fp.c:39:9: warning: context imbalance in 'unbal_d' - different lock contexts for basic block
 * check-error-end
 */
