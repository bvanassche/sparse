/*
 * Flat designated initializers targeting a trailing nested flexible-array
 * member must materialize the full aggregate rather than degrading to
 * zeroinitializer.
 */
struct Inner {
	int n;
	int a[];
};

struct Outer {
	int x;
	struct Inner in;
};

struct Pair {
	int p;
	int q;
};

struct InnerP {
	int n;
	struct Pair a[];
};

struct OuterP {
	int x;
	struct InnerP in;
};

struct Outer go2 = { .x = 1, .in.n = 2, .in.a[0] = 3, .in.a[1] = 4 };
struct Outer go3 = { .x = 1, .in = { .n = 2, .a = { 3, 4 } } };
struct Outer go4 = { .x = 1, .in.n = 2, .in.a = { 3, 4 } };
struct OuterP gp1 = { .x = 1, .in.n = 2, .in.a[0] = { 3, 4 }, .in.a[1] = { 5, 6 } };
struct OuterP gp2 = { .x = 1, .in.n = 2, .in.a = { { 3, 4 }, { 5, 6 } } };

/*
 * check-name: llvm-nested-flex-designated
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @go2 = global { i32, { i32, \\[2 x i32\\] } } { i32 1, { i32, \\[2 x i32\\] } { i32 2, \\[2 x i32\\] \\[i32 3, i32 4\\] } }
 * check-output-contains: @go3 = global { i32, { i32, \\[2 x i32\\] } } { i32 1, { i32, \\[2 x i32\\] } { i32 2, \\[2 x i32\\] \\[i32 3, i32 4\\] } }
 * check-output-contains: @go4 = global { i32, { i32, \\[2 x i32\\] } } { i32 1, { i32, \\[2 x i32\\] } { i32 2, \\[2 x i32\\] \\[i32 3, i32 4\\] } }
 * check-output-contains: @gp1 = global { i32, { i32, \\[2 x %struct.Pair\\] } } { i32 1, { i32, \\[2 x %struct.Pair\\] } { i32 2, \\[2 x %struct.Pair\\] \\[%struct.Pair { i32 3, i32 4 }, %struct.Pair { i32 5, i32 6 }\\] } }
 * check-output-contains: @gp2 = global { i32, { i32, \\[2 x %struct.Pair\\] } } { i32 1, { i32, \\[2 x %struct.Pair\\] } { i32 2, \\[2 x %struct.Pair\\] \\[%struct.Pair { i32 3, i32 4 }, %struct.Pair { i32 5, i32 6 }\\] } }
 * check-output-excludes: zeroinitializer
 */
