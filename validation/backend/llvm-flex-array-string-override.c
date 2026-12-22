struct Flex {
	int n;
	char s[];
};

struct Flex f_shorter = {
	.n = 1,
	.s = "hello",
	.s = { 'a' },
};

struct Flex f_longer = {
	.n = 2,
	.s = "hi",
	.s = { 'a', 'b', 'c', 'd' },
};

/*
 * check-name: llvm-flex-array-string-override
 * check-command: sparse-llvm-dis -Wno-decl $file
 * check-output-ignore
 * check-output-contains: @f_shorter = global { i32, \\[1 x i8\\] } { i32 1, \\[1 x i8\\] c"a" }
 * check-output-contains: @f_longer = global { i32, \\[4 x i8\\] } { i32 2, \\[4 x i8\\] c"abcd" }
 */
