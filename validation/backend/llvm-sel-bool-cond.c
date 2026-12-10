/*
 * output_op_sel() must not treat insn->itype (which shares a union slot with
 * insn->src3) as the fallback condition ctype when converting OP_SEL's
 * condition pseudo; it must pass &int_ctype instead.
 */
extern int gx[2];

int sel_sym(int a, int b)
{
	int *p = gx;

	return p ? a : b;
}

int sel_arg(int c, int a, int b)
{
	return c ? a : b;
}

void *sel_ptr(int c, void *p, void *q)
{
	return c ? p : q;
}

/*
 * check-name: llvm-sel-bool-cond
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @sel_sym(
 * check-output-contains: select i1
 * check-output-contains: define i32 @sel_arg(
 * check-output-contains: define \\(i8\\*\\|ptr\\) @sel_ptr(
 */
