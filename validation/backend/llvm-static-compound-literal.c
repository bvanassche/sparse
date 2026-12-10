struct pair {
	int a;
	long b;
};

static struct pair g_pair = { .a = 3, .b = 9 };

struct pair *get_static_cl(void)
{
	return &(static struct pair){ .a = 7, .b = 11 };
}

struct list {
	struct list *next;
};

static struct list g_self = { &g_self };

void ext_fn(void);
void def_fn(void) {}
static void stat_fn(void) {}

struct ops {
	void (*fn)(void);
};

static struct ops g_ops_ext = { ext_fn };
static struct ops g_ops_def = { def_fn };
static struct ops g_ops_stat = { stat_fn };

struct ops *get_ops_cl(void)
{
	return &(static struct ops){ ext_fn };
}

struct inner {
	int a;
	int b;
};

struct outer {
	struct inner in;
	int z;
};

static struct outer g_outer = { { 1, 2 }, 3 };

struct arr_s {
	int a[3];
	int b;
};

static struct arr_s g_arr_s = { { 1, 2, 3 }, 4 };

struct anon_s {
	struct {
		int a;
		int b;
	};
	int c;
};

static struct anon_s g_anon_s = { .a = 1, .b = 2, .c = 3 };

struct z_arr {
	int empty[0];
	int x;
};

static struct z_arr g_zarr = { .x = 5 };

struct empty_st {};
struct z_st {
	struct empty_st e;
	int x;
};

static struct z_st g_zst = { .x = 6 };

struct str_s {
	char s[8];
	int x;
};

static struct str_s g_str = { "hi", 42 };

struct range_2d {
	int a[3][2];
	int z;
};
static struct range_2d g_r2d = { .a = { [0 ... 1] = { 7, 8 } }, .z = 5 };

struct range_ps {
	struct inner a[4];
	int z;
};
static struct range_ps g_rps = { .a = { [0 ... 2] = { 3, 4 } }, .z = 5 };

struct node {
	struct node *next;
	int v;
};
static struct node g_mut_b;
static struct node g_mut_a = { &g_mut_b, 1 };
static struct node g_mut_b = { &g_mut_a, 2 };

extern struct node g_emut_b;
struct node g_emut_a = { &g_emut_b, 1 };
struct node g_emut_b = { &g_emut_a, 2 };

extern struct node g_ehead;
struct node *get_ehead(void)
{
	return &g_ehead;
}
struct node g_ehead = { &g_ehead, 7 };

extern int g_fwd_x;
struct fwd_p {
	int *p;
};
static struct fwd_p g_fwd_sp = { &g_fwd_x };
int g_fwd_x = 42;

static struct node g_rev = { &g_rev, 5 };
static struct node g_rev;

struct bool_arr {
	_Bool a[4];
	int z;
};
static struct bool_arr g_ba = { { 1, 0, 1, 0 }, 99 };

struct bool_fam {
	int n;
	_Bool data[];
};
static struct bool_fam g_bfam = { 2 };

struct pair *get_global(void)
{
	return &g_pair;
}

/*
 * check-name: llvm-static-compound-literal
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_pair = private global %struct\\.pair { i32 3, i[0-9]* 9 }
 * check-output-contains: private global %struct\\.pair { i32 7, i[0-9]* 11 }
 * check-output-contains: @g_self = private global %struct\\.list { \\(%struct\\.list\\*\\|ptr\\) @g_self }
 * check-output-contains: @g_ops_ext = private global %struct\\.ops { \\(.*\\*\\|ptr\\) @ext_fn }
 * check-output-contains: @g_ops_def = private global %struct\\.ops { \\(.*\\*\\|ptr\\) @def_fn }
 * check-output-contains: @g_ops_stat = private global %struct\\.ops { \\(.*\\*\\|ptr\\) @stat_fn }
 * check-output-contains: @g_outer = private global %struct\\.outer { %struct\\.inner { i32 1, i32 2 }, i32 3 }
 * check-output-contains: @g_arr_s = private global %struct\\.arr_s { \\[3 x i32\\] \\[i32 1, i32 2, i32 3\\], i32 4 }
 * check-output-contains: @g_anon_s = private global %struct\\.anon_s { %struct\\.anno { i32 1, i32 2 }, i32 3 }
 * check-output-contains: @g_zarr = private global %struct\\.z_arr { \\[0 x i32\\] zeroinitializer, i32 5 }
 * check-output-contains: @g_zst = private global %struct\\.z_st { %struct\\.empty_st zeroinitializer, i32 6 }
 * check-output-contains: @g_str = private global %struct\\.str_s { \\[8 x i8\\] c"hi\\\\00\\\\00\\\\00\\\\00\\\\00\\\\00", i32 42 }
 * check-output-contains: @g_r2d = private global %struct\\.range_2d { \\[3 x \\[2 x i32\\]\\] \\[\\[2 x i32\\] \\[i32 7, i32 8\\], \\[2 x i32\\] \\[i32 7, i32 8\\], \\[2 x i32\\] zeroinitializer\\], i32 5 }
 * check-output-contains: @g_rps = private global %struct\\.range_ps { \\[4 x %struct\\.inner\\] \\[%struct\\.inner { i32 3, i32 4 }, %struct\\.inner { i32 3, i32 4 }, %struct\\.inner { i32 3, i32 4 }, %struct\\.inner zeroinitializer\\], i32 5 }
 * check-output-contains: @g_mut_b = private global %struct\\.node { \\(%struct\\.node\\*\\|ptr\\) @g_mut_a, i32 2 }
 * check-output-contains: @g_mut_a = private global %struct\\.node { \\(%struct\\.node\\*\\|ptr\\) @g_mut_b, i32 1 }
 * check-output-contains: @g_emut_a = global %struct\\.node { \\(%struct\\.node\\*\\|ptr\\) @g_emut_b, i32 1 }
 * check-output-contains: @g_emut_b = global %struct\\.node { \\(%struct\\.node\\*\\|ptr\\) @g_emut_a, i32 2 }
 * check-output-contains: @g_ehead = global %struct\\.node { \\(%struct\\.node\\*\\|ptr\\) @g_ehead, i32 7 }
 * check-output-contains: @g_fwd_sp = private global %struct\\.fwd_p { \\(i32\\*\\|ptr\\) @g_fwd_x }
 * check-output-contains: @g_fwd_x = global i32 42
 * check-output-contains: @g_rev = private global %struct\\.node { \\(%struct\\.node\\*\\|ptr\\) @g_rev, i32 5 }
 * check-output-contains: @g_ba = private global %struct\\.bool_arr { \\[4 x i1\\] \\[i1 true, i1 false, i1 true, i1 false\\], i32 99 }
 * check-output-contains: @g_bfam = private global %struct\\.bool_fam { i32 2, \\[0 x i1\\] zeroinitializer }
 * check-output-excludes: @g_mut_b\\.1
 * check-output-excludes: @g_emut_b\\.1
 * check-output-excludes: @g_ehead\\.1
 * check-output-excludes: @g_fwd_x\\.1
 * check-output-excludes: @g_rev\\.1
 * check-output-excludes: external global void
 */
