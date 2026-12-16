struct Inner {
	int n;
	char s[];
};

struct Outer {
	int k;
	struct Inner in;
};

struct Outer o_shorter = {
	.k = 1,
	.in = { .n = 1, .s = "hello" },
	.in.s = { 'a' },
};

struct Outer o_longer = {
	.k = 2,
	.in = { .n = 2, .s = "hi" },
	.in.s = { 'a', 'b', 'c', 'd' },
};

/*
 * check-name: llvm-nested-flex-string-override
 * check-command: sparse-llvm-dis -Wno-decl $file
 * check-output-ignore
 * check-output-contains: @o_shorter = global { i32, { i32, \\[1 x i8\\] } } { i32 1, { i32, \\[1 x i8\\] } { i32 1, \\[1 x i8\\] c"a" } }
 * check-output-contains: @o_longer = global { i32, { i32, \\[4 x i8\\] } } { i32 2, { i32, \\[4 x i8\\] } { i32 2, \\[4 x i8\\] c"abcd" } }
 */
