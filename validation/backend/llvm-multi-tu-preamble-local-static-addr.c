/*
 * Function-local static objects of preamble static (or static inline)
 * functions that are referenced only through another local static's
 * initializer (including multi-hop pointer chains) must be registered in
 * preamble_local_statics so each translation unit gets its own instance.
 */
int f2(void)
{
	return counter() + counter_multihop() + counter_inline();
}

/*
 * check-name: llvm-multi-tu-preamble-local-static-addr
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-local-static-addr.inc backend/llvm-multi-tu-preamble-local-static-addr-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @c = private global i32 10,
 * check-output-contains: @c\\.[0-9][0-9]* = private global i32 10,
 * check-output-contains: @p = private global \\([^,]*\\*\\|ptr\\) @c,
 * check-output-contains: @p\\.[0-9][0-9]* = private global \\([^,]*\\*\\|ptr\\) @c\\.[0-9][0-9]*,
 * check-output-contains: @m = private global i32 20,
 * check-output-contains: @m\\.[0-9][0-9]* = private global i32 20,
 * check-output-contains: @mp = private global \\([^,]*\\*\\|ptr\\) @m,
 * check-output-contains: @mp\\.[0-9][0-9]* = private global \\([^,]*\\*\\|ptr\\) @m\\.[0-9][0-9]*,
 * check-output-contains: @mpp = private global \\([^,]*\\*\\|ptr\\) @mp,
 * check-output-contains: @mpp\\.[0-9][0-9]* = private global \\([^,]*\\*\\|ptr\\) @mp\\.[0-9][0-9]*,
 * check-output-contains: @ic = private global i32 30,
 * check-output-contains: @ic\\.[0-9][0-9]* = private global i32 30,
 * check-output-contains: @ip = private global \\([^,]*\\*\\|ptr\\) @ic,
 * check-output-contains: @ip\\.[0-9][0-9]* = private global \\([^,]*\\*\\|ptr\\) @ic\\.[0-9][0-9]*,
 */
