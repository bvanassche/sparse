/*
 * Referencing a failed static array definition through an unsized block-scope
 * extern declaration must still emit the sized array global from its
 * same_decl_chain.
 */
extern int ext;
static int arr[4] = { (int)(long)&ext };

int *get_arr(void)
{
	extern int arr[];
	return arr;
}

/*
 * check-name: llvm-failed-static-block-extern
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @arr = private global \\[4 x i32\\] zeroinitializer
 * check-output-excludes: \\[1 x i32\\]
 * check-error-start
backend/llvm-failed-static-block-extern.c:7:24: warning: can't initialize type: int
backend/llvm-failed-static-block-extern.c:7:21: warning: can't initialize type: int static [toplevel] arr[4]
 * check-error-end
 */
