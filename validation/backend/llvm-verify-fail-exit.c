/*
 * sparse-llvm must exit with a non-zero status without writing any
 * bitcode if LLVM module verification fails. An unreachable switch branch
 * directly targeting an OP_PHI merge block omits the incoming PHI entry.
 */
int f(int x)
{
	int y = 0;

	switch (x) {
	case 0 ... 1:
		break;
	default:
		y = 1;
		break;
	}
	return y;
}

/*
 * check-name: llvm-verify-fail-exit
 * check-command: sparse-llvm -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-ignore
 */
