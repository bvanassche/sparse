/*
 * Dereferencing a string literal (*"xy", *"hello") has scalar char type, not
 * array type, so sparse-llvm must initialize only the targeted single byte
 * instead of overwriting the enclosing byte array.
 */
struct S {
	char buf[4];
};

struct S s = {
	.buf = "abcd",
	.buf[0] = *"xy",
};

char a[4] = { *"hello" };

/*
 * check-name: llvm-string-deref-init
 * check-command: sparse-llvm-dis -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-contains: @s = global %struct\\.S { \\[4 x i8\\] c"xbcd" }
 * check-output-contains: @a = global \\[4 x i8\\] c"h\\\\00\\\\00\\\\00"
 */
