/*
 * Designated overrides of zero-sized nested flexible-array wrapper structs
 * (such as the DECLARE_FLEX_ARRAY pattern) must clear previously initialized
 * flexible array elements instead of retaining stale trailing values.
 */
struct Empty {
};

struct FlexWrap {
	struct Empty __empty;
	int a[];
};

struct Outer {
	int x;
	struct FlexWrap fw;
};

struct Outer g1 = { .x = 1, .fw = { .a = { 10, 20 } }, .fw = { } };
struct Outer g2 = { .x = 1, .fw = { .a = { 10, 20 } }, .fw = { .a = { 30 } } };
struct Outer g3 = { .x = 1, .fw = { .a = { 10, 20 } }, .fw.a = { 30 } };
struct Outer g4 = { .x = 1, .fw = { .a = { 10, 20 } }, .fw.a = { } };

/*
 * check-name: llvm-nested-flex-zero-override
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g1 = global %struct\.Outer { i32 1, %struct\.FlexWrap zeroinitializer }
 * check-output-contains: @g2 = global { i32, { %struct\.Empty, \\[1 x i32\\] } } { i32 1, { %struct\.Empty, \\[1 x i32\\] } { %struct\.Empty zeroinitializer, \\[1 x i32\\] \\[i32 30\\] } }
 * check-output-contains: @g3 = global { i32, { %struct\.Empty, \\[1 x i32\\] } } { i32 1, { %struct\.Empty, \\[1 x i32\\] } { %struct\.Empty zeroinitializer, \\[1 x i32\\] \\[i32 30\\] } }
 * check-output-contains: @g4 = global %struct\.Outer { i32 1, %struct\.FlexWrap zeroinitializer }
 * check-output-excludes: i32 20
 */
