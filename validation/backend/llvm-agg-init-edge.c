/*
 * Verify aggregate constant initializers in sparse-llvm: subobject override
 * zeroing (including empty {} overrides and string byte overrides), top-level
 * aggregate/2D/range arrays, single strings inside nested/anonymous structs
 * and 2D char arrays, and mixed range/single/inner-range/string+char arrays.
 */
struct P {
	int x, y;
};
struct S {
	struct P p;
	int z;
};
constexpr struct S cs1 = { .p.y = 9, .p = { .x = 1 }, .z = 3 };
_Static_assert(cs1.p.x == 1 && cs1.p.y == 0 && cs1.z == 3, "cs1");
constexpr struct S cs2 = { .p.y = 9, .p = {}, .z = 3 };
_Static_assert(cs2.p.x == 0 && cs2.p.y == 0 && cs2.z == 3, "cs2");

struct T {
	int a[2];
};
struct T t_ov = { .a[1] = 9, .a = { 1 } };

struct SB {
	char s[4];
};
struct SB sb1 = { .s = "abcd", .s[1] = 'X' };
struct SB sb2 = { .s[1] = 'X', .s = "ab" };

struct P a_braced[2] = { { 1, 2 }, { 3, 4 } };
struct P a_range[3] = { [0 ... 2] = { 1, 2 } };
struct P a_desig[2] = { [0].y = 5, [1].x = 9 };
int m2d[2][2] = { { 1, 2 }, { 3, 4 } };
int i_range[4] = { [0 ... 3] = 7 };
char s_range[2][4] = { [0 ... 1] = "ab" };

struct Inner {
	char s[4];
};
struct Outer {
	struct Inner in;
};
struct Outer o1 = { { "ab" } };
struct Anon {
	struct {
		char s[4];
	};
};
struct Anon o2 = { { "ab" } };
struct Mat {
	char a[2][4];
};
struct Mat o3 = { { "ab" } };

struct S1 {
	struct P a[3];
};
struct S1 s1 = { .a = { [0 ... 1] = { 1, 2 }, [2] = { 3, 4 } } };
struct S2 {
	int m[2][2];
};
struct S2 s2 = { .m = { [0] = { [0 ... 1] = 5 } } };
struct S3 {
	char a[2][4];
};
struct S3 s3 = { .a = { [0] = "ab", [1][2] = 'x' } };

struct P a_rng_ov[3] = { [0 ... 2] = { 1, 2 }, [1].y = 9 };
int m_rng_ov[3][2] = { [0 ... 2] = { 10, 20 }, [1][1] = 99 };
struct SB sb_rng_ov[2] = { [0 ... 1] = { "abcd" }, [1].s[2] = 'Z' };
struct S1 s1_rng_ov = { .a = { [0 ... 1] = { 1, 2 } }, .a[0].y = 9 };
int m3_rng_ov[2][2][2] = { [0 ... 1] = { [0 ... 1] = { 1, 2 } }, [0][1][1] = 9 };

int tent_arr[];
int *p_tent_arr = tent_arr;
int tent_arr[3];

static int st_tent_arr[];
static int *p_st_tent_arr = st_tent_arr;
static int st_tent_arr[4];

extern int ext_sized[3];
int ext_sized[];

/* Inner GNU range initializers, range subobject overrides, and range EXPR_POS */
struct P a_inner_rng[2][2] = { [0][0 ... 1] = { 1, 2 } };
struct P a_inner_rng4[2][4] = { [0][0 ... 3] = { 3, 4 } };

struct PadIn {
	int pad;
	struct P in;
};
struct PadIn o_rng_sub[2] = {
	[0 ... 1] = { 10, { 1, 2 } },
	[0 ... 1].in = { .y = 99 }
};

struct P a_rng_pos[3] = { [0 ... 2].y = 99 };
int b_rng_pos[2][3] = { [0 ... 1][2] = 7 };

/*
 * check-name: llvm-agg-init-edge
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-contains: @cs1 = private constant %struct\\.S { %struct\\.P { i32 1, i32 0 }, i32 3 }
 * check-output-contains: @cs2 = private constant %struct\\.S { %struct\\.P zeroinitializer, i32 3 }
 * check-output-contains: @t_ov = global %struct\\.T { \\[2 x i32\\] \\[i32 1, i32 0\\] }
 * check-output-contains: @sb1 = global %struct\\.SB { \\[4 x i8\\] c"aXcd" }
 * check-output-contains: @sb2 = global %struct\\.SB { \\[4 x i8\\] c"ab\\\\00\\\\00" }
 * check-output-contains: @a_braced = global \\[2 x %struct\\.P\\] \\[%struct\\.P { i32 1, i32 2 }, %struct\\.P { i32 3, i32 4 }\\]
 * check-output-contains: @a_range = global \\[3 x %struct\\.P\\] \\[%struct\\.P { i32 1, i32 2 }, %struct\\.P { i32 1, i32 2 }, %struct\\.P { i32 1, i32 2 }\\]
 * check-output-contains: @a_desig = global \\[2 x %struct\\.P\\] \\[%struct\\.P { i32 0, i32 5 }, %struct\\.P { i32 9, i32 0 }\\]
 * check-output-contains: @m2d = global \\[2 x \\[2 x i32\\]\\] \\[\\[2 x i32\\] \\[i32 1, i32 2\\], \\[2 x i32\\] \\[i32 3, i32 4\\]\\]
 * check-output-contains: @i_range = global \\[4 x i32\\] \\[i32 7, i32 7, i32 7, i32 7\\]
 * check-output-contains: @s_range = global \\[2 x \\[4 x i8\\]\\] \\[\\[4 x i8\\] c"ab\\\\00\\\\00", \\[4 x i8\\] c"ab\\\\00\\\\00"\\]
 * check-output-contains: @o1 = global %struct\\.Outer { %struct\\.Inner { \\[4 x i8\\] c"ab\\\\00\\\\00" } }
 * check-output-contains: @o2 = global %struct\\.Anon { %struct\\.anno { \\[4 x i8\\] c"ab\\\\00\\\\00" } }
 * check-output-contains: @o3 = global %struct\\.Mat { \\[2 x \\[4 x i8\\]\\] \\[\\[4 x i8\\] c"ab\\\\00\\\\00", \\[4 x i8\\] zeroinitializer\\] }
 * check-output-contains: @s1 = global %struct\\.S1 { \\[3 x %struct\\.P\\] \\[%struct\\.P { i32 1, i32 2 }, %struct\\.P { i32 1, i32 2 }, %struct\\.P { i32 3, i32 4 }\\] }
 * check-output-contains: @s2 = global %struct\\.S2 { \\[2 x \\[2 x i32\\]\\] \\[\\[2 x i32\\] \\[i32 5, i32 5\\], \\[2 x i32\\] zeroinitializer\\] }
 * check-output-contains: @s3 = global %struct\\.S3 { \\[2 x \\[4 x i8\\]\\] \\[\\[4 x i8\\] c"ab\\\\00\\\\00", \\[4 x i8\\] c"\\\\00\\\\00x\\\\00"\\] }
 * check-output-contains: @a_rng_ov = global \\[3 x %struct\\.P\\] \\[%struct\\.P { i32 1, i32 2 }, %struct\\.P { i32 1, i32 9 }, %struct\\.P { i32 1, i32 2 }\\]
 * check-output-contains: @m_rng_ov = global \\[3 x \\[2 x i32\\]\\] \\[\\[2 x i32\\] \\[i32 10, i32 20\\], \\[2 x i32\\] \\[i32 10, i32 99\\], \\[2 x i32\\] \\[i32 10, i32 20\\]\\]
 * check-output-contains: @sb_rng_ov = global \\[2 x %struct\\.SB\\] \\[%struct\\.SB { \\[4 x i8\\] c"abcd" }, %struct\\.SB { \\[4 x i8\\] c"abZd" }\\]
 * check-output-contains: @s1_rng_ov = global %struct\\.S1 { \\[3 x %struct\\.P\\] \\[%struct\\.P { i32 1, i32 9 }, %struct\\.P { i32 1, i32 2 }, %struct\\.P zeroinitializer\\] }
 * check-output-contains: @m3_rng_ov = global \\[2 x \\[2 x \\[2 x i32\\]\\]\\] \\[\\[2 x \\[2 x i32\\]\\] \\[\\[2 x i32\\] \\[i32 1, i32 2\\], \\[2 x i32\\] \\[i32 1, i32 9\\]\\], \\[2 x \\[2 x i32\\]\\] \\[\\[2 x i32\\] \\[i32 1, i32 2\\], \\[2 x i32\\] \\[i32 1, i32 2\\]\\]\\]
 * check-output-contains: @tent_arr = global \\[3 x i32\\] zeroinitializer
 * check-output-contains: @p_tent_arr = global \\(i32\\* .*@tent_arr.*\\|ptr @tent_arr\\)
 * check-output-contains: @st_tent_arr = private global \\[4 x i32\\] zeroinitializer
 * check-output-contains: @p_st_tent_arr = private global \\(i32\\* .*@st_tent_arr.*\\|ptr @st_tent_arr\\)
 * check-output-contains: @ext_sized = global \\[3 x i32\\] zeroinitializer
 * check-output-contains: @a_inner_rng = global \\[2 x \\[2 x %struct\\.P\\]\\] \\[\\[2 x %struct\\.P\\] \\[%struct\\.P { i32 1, i32 2 }, %struct\\.P { i32 1, i32 2 }\\], \\[2 x %struct\\.P\\] zeroinitializer\\]
 * check-output-contains: @a_inner_rng4 = global \\[2 x \\[4 x %struct\\.P\\]\\] \\[\\[4 x %struct\\.P\\] \\[%struct\\.P { i32 3, i32 4 }, %struct\\.P { i32 3, i32 4 }, %struct\\.P { i32 3, i32 4 }, %struct\\.P { i32 3, i32 4 }\\], \\[4 x %struct\\.P\\] zeroinitializer\\]
 * check-output-contains: @o_rng_sub = global \\[2 x %struct\\.PadIn\\] \\[%struct\\.PadIn { i32 10, %struct\\.P { i32 0, i32 99 } }, %struct\\.PadIn { i32 10, %struct\\.P { i32 0, i32 99 } }\\]
 * check-output-contains: @a_rng_pos = global \\[3 x %struct\\.P\\] \\[%struct\\.P { i32 0, i32 99 }, %struct\\.P { i32 0, i32 99 }, %struct\\.P { i32 0, i32 99 }\\]
 * check-output-contains: @b_rng_pos = global \\[2 x \\[3 x i32\\]\\] \\[\\[3 x i32\\] \\[i32 0, i32 0, i32 7\\], \\[3 x i32\\] \\[i32 0, i32 0, i32 7\\]\\]
 */
