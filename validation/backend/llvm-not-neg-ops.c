/*
 * Verify OP_NOT and OP_NEG handle pointer operands via get_ioperand() and
 * invalid VOID operands without crashing LLVM IR construction.
 */
struct s_bad {
	int a;
};

__UINTPTR_TYPE__ not_ptr(void *p)
{
	return ~(__UINTPTR_TYPE__)p;
}

__UINTPTR_TYPE__ neg_ptr(void *p)
{
	return -(__UINTPTR_TYPE__)p;
}

int not_bad(struct s_bad v)
{
	return ~(int)v;
}

int neg_bad(struct s_bad v)
{
	return -(int)v;
}

/*
 * check-name: llvm-not-neg-ops
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(2): ptrtoint \\(i8\\*\\|ptr\\) %ARG1\\. to i
 * check-output-pattern(1): xor i.* -1
 * check-output-pattern(1): sub i.* 0, %ARG1\\.
 * check-output-pattern(2): ret i32 undef
 *
 * check-error-start
backend/llvm-not-neg-ops.c:21:18: warning: cast from non-scalar
backend/llvm-not-neg-ops.c:26:18: warning: cast from non-scalar
 * check-error-end
 */
