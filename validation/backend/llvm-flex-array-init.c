struct Sflex {
	int a;
	int b[];
};

static struct Sflex lf = { 1, { 2, 3 } };
static struct Sflex lf_desig = { 4, { [2] = 9 } };
static struct Sflex lf_rng = { 4, { [1 ... 2] = 7 } };
static struct Sflex lf_over = { 1, .b = { 2, 3 }, .b = { 9 } };
static struct Sflex lf_clear = { 1, .b = { 2, 3 }, .b = {} };
static struct Sflex le = { 1 };
static struct Sflex *pf = &lf;

struct Sstr {
	int n;
	char s[];
};

static struct Sstr ls = { 4, "hi" };
static struct Sstr ls2 = { 4, { 'a', 'b', 'c' } };

struct Sself {
	struct Sself *self;
	int b[];
};

static struct Sself self_s = { &self_s, { 11, 22 } };
static struct Sflex *cl_p = &(struct Sflex){ 10, { 20, 30, 40 } };

struct Pair {
	int x, y;
};

struct Spairflex {
	int a;
	struct Pair b[];
};

static struct Spairflex lpf = { 5, { { 6, 7 }, { 8, 9 } } };

struct Sflex *get_cl(void)
{
	static struct Sflex cl = { 7, { 8, 9, 10 } };

	return &cl;
}

/*
 * check-name: llvm-flex-array-init
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @lf = private global { i32, \\[2 x i32\\] } { i32 1, \\[2 x i32\\] \\[i32 2, i32 3\\] }, align 4
 * check-output-contains: @lf_desig = private global { i32, \\[3 x i32\\] } { i32 4, \\[3 x i32\\] \\[i32 0, i32 0, i32 9\\] }, align 4
 * check-output-contains: @lf_rng = private global { i32, \\[3 x i32\\] } { i32 4, \\[3 x i32\\] \\[i32 0, i32 7, i32 7\\] }, align 4
 * check-output-contains: @lf_over = private global { i32, \\[1 x i32\\] } { i32 1, \\[1 x i32\\] \\[i32 9\\] }, align 4
 * check-output-contains: @lf_clear = private global %struct\\.Sflex { i32 1, \\[0 x i32\\] zeroinitializer }, align 4
 * check-output-contains: @le = private global %struct\\.Sflex { i32 1, \\[0 x i32\\] zeroinitializer }, align 4
 * check-output-contains: @pf = private global \\(%struct\\.Sflex\\* .*@lf.*\\|ptr @lf\\), align 8
 * check-output-contains: @ls = private global { i32, \\[3 x i8\\] } { i32 4, \\[3 x i8\\] c"hi\\\\00" }, align 4
 * check-output-contains: @ls2 = private global { i32, \\[3 x i8\\] } { i32 4, \\[3 x i8\\] c"abc" }, align 4
 * check-output-contains: @self_s = private global { \\(%struct\\.Sself\\*\\|ptr\\), \\[2 x i32\\] } { \\(%struct\\.Sself\\* .*@self_s.*\\|ptr @self_s\\), \\[2 x i32\\] \\[i32 11, i32 22\\] }, align 8
 * check-output-contains: @\\.anon = private global { i32, \\[3 x i32\\] } { i32 10, \\[3 x i32\\] \\[i32 20, i32 30, i32 40\\] }, align 4
 * check-output-contains: @cl_p = private global \\(%struct\\.Sflex\\* .*@\\.anon.*\\|ptr @\\.anon\\), align 8
 * check-output-contains: @lpf = private global { i32, \\[2 x %struct\\.Pair\\] } { i32 5, \\[2 x %struct\\.Pair\\] \\[%struct\\.Pair { i32 6, i32 7 }, %struct\\.Pair { i32 8, i32 9 }\\] }, align 4
 * check-output-contains: @cl = private global { i32, \\[3 x i32\\] } { i32 7, \\[3 x i32\\] \\[i32 8, i32 9, i32 10\\] }, align 4
 */
