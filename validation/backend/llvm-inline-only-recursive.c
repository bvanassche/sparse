/*
 * Inline-only recursive definitions in TU1 or a -include preamble must not
 * emit out-of-line LLVM definitions that shadow TU2's external definitions,
 * and an inline-only recursive function without an external definition must
 * remain an external declaration.
 */
int pre_c99_rec(int n)
{
	return n * 2;
}

int pre_gi_rec(int n)
{
	return n * 3;
}

int tu_c99_rec(int n)
{
	return n * 5;
}

int tu_gi_rec(int n)
{
	return n * 7;
}

/*
 * check-name: llvm-inline-only-recursive
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-inline-only-recursive.inc backend/llvm-inline-only-recursive-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: define i32 @pre_c99_rec(i32
 * check-output-contains: mul i32 .*, 2$
 * check-output-contains: define i32 @pre_gi_rec(i32
 * check-output-contains: mul i32 .*, 3$
 * check-output-contains: define i32 @tu_c99_rec(i32
 * check-output-contains: mul i32 .*, 5$
 * check-output-contains: define i32 @tu_gi_rec(i32
 * check-output-contains: mul i32 .*, 7$
 * check-output-contains: declare i32 @ext_only_rec(i32)
 * check-output-excludes: define .*@ext_only_rec
 *
 * check-error-start
backend/llvm-inline-only-recursive.c:7:5: warning: multiple definitions for function 'pre_c99_rec'
backend/llvm-inline-only-recursive.c: note: in included file (through builtin):
backend/llvm-inline-only-recursive.inc:1:12:  the previous one is here
backend/llvm-inline-only-recursive.c:12:5: warning: multiple definitions for function 'pre_gi_rec'
backend/llvm-inline-only-recursive.inc:6:47:  the previous one is here
 * check-error-end
 */
