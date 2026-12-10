/*
 * sparse-llvm must exit with a non-zero status without writing any
 * bitcode if LLVM module verification fails. Returning a member of a union
 * that is passed by value currently triggers such a verification failure.
 * Replace this test case if that verification failure gets fixed.
 */
union u {
	int i;
	float f;
};

float f(union u x)
{
	return x.f;
}

/*
 * check-name: llvm-verify-fail-exit
 * check-command: sparse-llvm -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-ignore
 */
