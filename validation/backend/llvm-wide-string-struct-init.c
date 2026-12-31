/*
 * When output_data() returns NULL for an unsupported wide string literal
 * inside a struct initializer, fall back to a private zeroinitializer global
 * instead of discarding the entire enclosing struct initializer.
 */
struct S {
	int x;
	const int *ws;
};

const struct S g = { 42, L"hi" };

/*
 * check-name: llvm-wide-string-struct-init
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g = constant %struct\\.S { i32 42, ptr @\\.anon }
 * check-output-contains: @\\.anon = private constant \\[3 x i32\\] zeroinitializer, align 4
 * check-error-start
backend/llvm-wide-string-struct-init.c:11:26: warning: can't initialize type: int static [addressable] [3]
 * check-error-end
 */
