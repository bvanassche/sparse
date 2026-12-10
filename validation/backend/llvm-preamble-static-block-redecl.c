/*
 * Verify sparse-llvm emits internal definitions for TU static inline callees
 * reached through block-scope and file-scope extern redeclarations of
 * preamble static objects and functions.
 */

static inline int tu_hook1(int x)
{
	return x + 10;
}

static inline int tu_hook2(int x)
{
	return x + 20;
}

static inline int tu_hook3(int x)
{
	return x + 30;
}

static inline int tu_hook4(int x)
{
	return x + 40;
}

static inline int tu_hook5(int x)
{
	return x + 50;
}

extern int (*const pre_fp_file)(int);

int call_file_obj(int x)
{
	return pre_fp_file(x);
}

int call_block_obj(int x)
{
	extern int (*const pre_fp)(int);

	return pre_fp(x);
}

int call_block_fn(int x)
{
	extern int pre_direct(int);

	return pre_direct(x);
}

int call_inner(int x)
{
	return pre_fn_inner(x) + pre_fn_inner_obj(x);
}

/*
 * check-name: llvm-preamble-static-block-redecl
 * check-command: sparse-llvm-dis -Wno-decl -include preamble-static-block-redecl.inc $file
 *
 * check-output-ignore
 * check-output-contains: define internal i32 @tu_hook1(
 * check-output-contains: define internal i32 @tu_hook2(
 * check-output-contains: define internal i32 @tu_hook3(
 * check-output-contains: define internal i32 @tu_hook4(
 * check-output-contains: define internal i32 @tu_hook5(
 * check-output-excludes: declare .*@tu_hook
 */
