static int a[] = { [1 << 26] = 0 };

int get0(void)
{
	return a[0];
}

/*
 * check-name: llvm-unsized-array-size-overflow
 * check-command: sparse-llvm -m64 -std=c23 -Wno-decl $file
 *
 * check-exit-value: 1
 * check-error-start
backend/llvm-unsized-array-size-overflow.c:1:12: error: array is too large
backend/llvm-unsized-array-size-overflow.c:1:23: error: index out of bounds in initializer
 * check-error-end
 */
