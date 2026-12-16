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

void bal_q(void)
{
	if (trylock_q())
		unlock();
}

/*
 * check-name: llvm-context-fp
 * check-command: sparse-llvm-dis --arch=x86_64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: fcmp une float %R[0-9][0-9]*\., 0\.000000e\+00
 * check-output-contains: fcmp une double %R[0-9][0-9]*\., 0\.000000e\+00
 * check-output-contains: fcmp une fp128 %R[0-9][0-9]*\\., \\(0\\.000000e+00\\|0xL00000000000000000000000000000000\\)
 */
