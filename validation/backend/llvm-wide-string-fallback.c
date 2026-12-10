/*
 * Wide-string array initializers must not emit mismatched i8 arrays or
 * corrupt LLVM bitcode in sparse-llvm.
 */
struct ok_s {
	int v;
};
static struct ok_s g_ok = { 1 };

static __WCHAR_TYPE__ wstrs[2][4] = { L"a", L"bc" };
static __WCHAR_TYPE__ wstr[4] = L"a";

/*
 * check-name: llvm-wide-string-fallback
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_ok = private global %struct\\.ok_s { i32 1 }
 * check-output-excludes: @wstrs =
 * check-output-excludes: @wstr =
 *
 * check-error-start
backend/llvm-wide-string-fallback.c:10:39: warning: can't initialize type: int
backend/llvm-wide-string-fallback.c:10:37: warning: can't initialize type: int static [toplevel] wstrs[2][4]
backend/llvm-wide-string-fallback.c:11:33: warning: can't initialize type: int static [toplevel] wstr[4]
 * check-error-end
 */
