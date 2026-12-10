/*
 * GNU Elvis expressions (a ? : b, where expr->cond_true is NULL) must reuse
 * the evaluated condition storage on the true path in both emit_select_expr()
 * and emit_conditional_expr() instead of dropping codegen or leaving the
 * result stack slot uninitialized.
 */
static int side;

int elvis_select(int a, int b)
{
	return a ? : b;
}

int elvis_cond(int a, int b)
{
	return a ? : (side = b);
}

/*
 * check-name: compile-i386-elvis
 * check-command: compile -m32 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^elvis_select:
 * check-output-contains: cmovz
 * check-output-contains: ^elvis_cond:
 * check-output-pattern(2): movl[[:space:]]*%eax, (%esp)[[:space:]]*# \\.\\.\\.\\. end copy
 */
