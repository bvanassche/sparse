/*
 * Multi-TU sparse-llvm compilation must keep static (private) globals isolated
 * from extern declarations and external definitions of the same name in later
 * translation units, and must clear global constantness on mutable definitions.
 */
int x = 1;
int y = 2;
int a[3] = { 3, 4, 5 };

void set_y3(int v)
{
	y = v;
}

int xkind_fn(void)
{
	return 7;
}

int xkind_var = 99;

int get_x_blk(void)
{
	extern int x;
	return x;
}

/*
 * check-name: llvm-multi-tu-static
 * check-command: sparse-llvm-dis -Wno-decl ./backend/llvm-multi-tu-static-tu1.inc ./backend/llvm-multi-tu-static-tu2.inc $file
 *
 * check-output-ignore
 * check-output-contains: @x\\.static = private global i32 10
 * check-output-contains: @y\\.static = private constant i32 20
 * check-output-contains: @a\\.static = private global \\[2 x i32\\] \\[i32 30, i32 40\\]
 * check-output-contains: @x = global i32 1
 * check-output-contains: @y = global i32 2
 * check-output-contains: @a = global \\[3 x i32\\] \\[i32 3, i32 4, i32 5\\]
 * check-output-contains: load i32, \\(i32\\*\\|ptr\\) @x\\.static,
 * check-output-contains: load i32, \\(i32\\* .*@a\\.static.*\\|ptr @a\\.static,\\)
 * check-output-contains: load i32, \\(i32\\*\\|ptr\\) @x,
 * check-output-contains: load i32, \\(i32\\*\\|ptr\\) @y,
 * check-output-contains: load i32, \\(i32\\* .*@a.*\\|ptr @a,\\)
 * check-output-contains: store i32 %ARG1\\., \\(i32\\*\\|ptr\\) @y,
 * check-output-contains: @fn_ptr1 = global \\(.*\\*\\|ptr\\) @fn_iso\\.static,
 * check-output-contains: @fn_ptr2 = global \\(.*\\*\\|ptr\\) @fn_iso,
 * check-output-contains: define internal i32 @fn_iso\\.static()
 * check-output-contains: declare i32 @fn_iso()
 * check-output-contains: @xkind_fn\\.static = private global i32 42
 * check-output-contains: define i32 @xkind_fn()
 * check-output-contains: define internal i32 @xkind_var\\.static()
 * check-output-contains: @xkind_var = global i32 99
 * check-output-excludes: @x\\.[0-9]
 * check-output-excludes: @y\\.[0-9]
 * check-output-excludes: @a\\.[0-9]
 * check-output-excludes: @y =.*constant
 */
