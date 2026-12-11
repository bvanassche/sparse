int huge_sw(int x)
{
	switch (x) {
	case 0 ... 100000:
		return 1;
	default:
		return 0;
	}
}

/*
 * check-name: llvm-switch-huge-range-error
 * check-command: sparse-llvm -std=gnu23 -Wno-decl $file
 *
 * check-exit-value: 1
 * check-error-start
backend/llvm-switch-huge-range-error.c:3:17: error: switch case range too large
 * check-error-end
 */
