/*
 * Wide string literals in function bodies must use the same interned,
 * wchar_t-sized and aligned constant global lowering as global initializers
 * rather than emitting an unaligned narrow [len x i8] global.
 */
int f(void)
{
	return L"abc"[2];
}

const char *g1(void)
{
	return "hello";
}

const char *g2(void)
{
	return "hello";
}

/*
 * check-name: llvm-wide-string-fn-body
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: = private constant \\[4 x i32\\] zeroinitializer, align 4
 * check-output-excludes: \\[4 x i8\\] c"abc
 * check-output-pattern(1): = private constant \\[6 x i8\\] c"hello\\\\00", align 1
 * check-error-ignore
 */
