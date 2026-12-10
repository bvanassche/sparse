/*
 * Preamble static objects initialized with the address of a TU static
 * inline function must cause each translation unit referencing them to
 * emit its own internal definition of those static inline functions.
 */
int call_tu2(int x)
{
	return pre_fp(x) + pre_call(x) + pre_arr[0](x) + cyc_a.other->fn(x);
}

static inline int tu_hook(int x)
{
	return x + 100;
}

static inline int tu_hook2(int x)
{
	return x + 200;
}

static inline int tu_hook3(int x)
{
	return x + 300;
}

/*
 * check-name: llvm-multi-tu-preamble-static-obj-inline-callee
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-static-obj-inline-callee.inc backend/llvm-multi-tu-preamble-static-obj-inline-callee-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: define internal i32 @tu_hook(i32
 * check-output-contains: define internal i32 @tu_hook\\.[0-9][0-9]*(i32
 * check-output-contains: define internal i32 @tu_hook2(i32
 * check-output-contains: define internal i32 @tu_hook2\\.[0-9][0-9]*(i32
 * check-output-contains: define internal i32 @tu_hook3(i32
 * check-output-contains: define internal i32 @tu_hook3\\.[0-9][0-9]*(i32
 * check-output-pattern(6): define internal i32 @tu_hook
 * check-output-pattern(1): add i32 .*, 10$
 * check-output-pattern(1): add i32 .*, 20$
 * check-output-pattern(1): add i32 .*, 30$
 * check-output-pattern(1): add i32 .*, 100$
 * check-output-pattern(1): add i32 .*, 200$
 * check-output-pattern(1): add i32 .*, 300$
 * check-output-excludes: declare i32 @tu_hook
 */
