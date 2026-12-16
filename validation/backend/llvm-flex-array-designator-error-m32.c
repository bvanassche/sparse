struct S {
	int n;
	int a[];
};

static struct S bad_huge = { 1, { [1ULL << 32] = 5 } };
static struct S bad_shift = { 1, { [1 << 30] = 5 } };
static struct S bad_rev = { 1, { [2 ... 0] = 5 } };

/*
 * check-name: llvm-flex-array-designator-error-m32
 * check-command: sparse-llvm -m32 -std=gnu23 -Wno-decl $file
 *
 * check-exit-value: 1
 * check-error-start
backend/llvm-flex-array-designator-error-m32.c:8:35: warning: nonsense array initializer index range
backend/llvm-flex-array-designator-error-m32.c:6:41: error: index out of bounds in initializer
backend/llvm-flex-array-designator-error-m32.c:7:39: error: index out of bounds in initializer
backend/llvm-flex-array-designator-error-m32.c:8:35: error: index out of bounds in initializer
 * check-error-end
 */
