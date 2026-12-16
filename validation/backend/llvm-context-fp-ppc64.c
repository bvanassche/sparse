extern long double trylock_ld(void) __attribute__((context(0, -1)));
extern void unlock(void) __attribute__((context(1, 0)));

void bal_ld(void)
{
	if (trylock_ld())
		unlock();
}

/*
 * check-name: llvm-context-fp-ppc64
 * check-command: sparse-llvm-dis --arch=ppc64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: fcmp une ppc_fp128 %R[0-9][0-9]*\\., \\(0\\.000000e+00\\|0xM00000000000000000000000000000000\\)
 */
