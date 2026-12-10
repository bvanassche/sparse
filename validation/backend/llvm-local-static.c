/*
 * Function-local static variables must cache their private LLVM global in
 * sym->aux (rather than creating a fresh external global per reference),
 * and fallback static globals and local variables must receive private
 * linkage so external definitions of the same name in later translation
 * units evict them instead of hijacking them.
 */
int inc_counter(void)
{
	static int counter;
	counter = counter + 1;
	return counter;
}

int inc_init(void)
{
	static int init_val = 10;
	init_val = init_val + 1;
	return init_val;
}

int inc_tls(void)
{
	static _Thread_local int tls_v;
	tls_v = tls_v + 1;
	return tls_v;
}

int fb_u = 42;
int loc_coll = 43;
int auto_coll = 44;

int get_ext_vals(void)
{
	return fb_u + loc_coll + auto_coll;
}

static int blk_sv = 42;
int get_blk_sv(void)
{
	extern int blk_sv;
	return blk_sv;
}

void set_blk_sv(int v)
{
	extern int blk_sv;
	blk_sv = v;
}

static int blk_sa[3] = { 10, 20, 30 };
int get_blk_sa0(void)
{
	extern int blk_sa[];
	return blk_sa[0];
}

struct blk_s { int a; int b; };
static struct blk_s blk_ss = { 11, 22 };
int get_blk_ssa(void)
{
	extern struct blk_s blk_ss;
	return blk_ss.a;
}

/*
 * check-name: llvm-local-static
 * check-command: sparse-llvm-dis -Wno-decl ./backend/llvm-local-static-tu1.inc $file
 *
 * check-error-start
./backend/llvm-local-static-tu1.inc:6:26: warning: can't initialize type: union u_fb static [addressable] [toplevel] fb_u
 * check-error-end
 *
 * check-output-ignore
 * check-output-contains: @counter = private global i32 0,
 * check-output-excludes: @counter\\.
 * check-output-contains: @init_val = private global i32 10,
 * check-output-contains: @tls_v = private thread_local global i32 0,
 * check-output-contains: @fb_u\\.static = private global { \\[8 x i8\\] } zeroinitializer
 * check-output-contains: @fb_u = global i32 42,
 * check-output-contains: @loc_coll\\.static = private global i32 0,
 * check-output-contains: @loc_coll = global i32 43,
 * check-output-contains: @auto_coll\\.static = private global i32 0
 * check-output-contains: @auto_coll = global i32 44,
 * check-output-excludes: @fb_u\\.[0-9]
 * check-output-excludes: @loc_coll\\.[0-9]
 * check-output-excludes: @auto_coll\\.[0-9]
 * check-output-contains: @blk_sv = private global i32 42,
 * check-output-excludes: @blk_sv\\.[0-9]
 * check-output-contains: @blk_sa = private global \\[3 x i32\\] \\[i32 10, i32 20, i32 30\\],
 * check-output-excludes: @blk_sa\\.[0-9]
 * check-output-contains: @blk_ss = private global %struct\\.blk_s { i32 11, i32 22 },
 * check-output-excludes: @blk_ss\\.[0-9]
 * check-output-excludes: external global
 */
