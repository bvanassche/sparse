/*
 * Flexible array members nested inside an array element or non-final struct
 * member must not grow the element type and emit invalid LLVM bitcode.
 */
struct S {
	int n;
	int a[];
};

struct O {
	struct S s;
	int y;
};

struct S arr[2] = { [0 ... 1].a = { 2 } };
struct S arr2[2] = { [0] = { .n = 1, .a = { 2 } } };
struct O o1 = { .s = { .n = 1, .a = { 2 } } };

/*
 * check-name: llvm-flex-array-nested-invalid
 * check-command: sparse-llvm-dis -m64 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @arr = global \\[2 x %struct\\.S\\] zeroinitializer
 * check-output-contains: @arr2 = global \\[2 x %struct\\.S\\] zeroinitializer
 * check-output-excludes: \\[1 x i32\\]
 * check-error-ignore
 */
