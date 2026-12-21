/*
 * OP_PHI nodes created by rewrite_load_instruction() must be hoisted to the
 * top of their basic block so LLVM verifies the module and flow.c
 * remove_phisources() updates them when VRP or flow simplification prunes
 * incoming edges.
 */
int mode_a(int c, int a, int b)
{
	int x;
	int *p = &x;

	if (c == 0)
		*p = 1;
	else if (c == 1)
		*p = 2;
	else
		*p = 3;
	int y = a + b;
	return y + *p;
}

int mode_b(int c, int a, int b)
{
	int x;
	int *p = &x;

	if (c > 0) {
		*p = 1;
		if (c < 0)
			goto merge;
		*p = 2;
		goto merge;
	}
	*p = 3;
merge:;
	int y = a * b;
	return y + *p;
}

/*
 * check-name: llvm-memops-phi-hoist
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @mode_a
 * check-output-contains: define i32 @mode_b
 * check-output-contains: = phi i32
 */
