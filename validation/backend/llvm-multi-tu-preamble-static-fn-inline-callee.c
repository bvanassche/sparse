/*
 * A non-inline static function defined in the preamble that calls a static
 * function that each translation unit defines as a static inline function
 * must call the definition of the translation unit that uses it. Hence that
 * definition must be emitted in each such translation unit, also if the
 * preamble function is only called indirectly, e.g. from another preamble
 * function or from a preamble inline function.
 */
int call_tu2(int x)
{
	return pre_direct(x) + pre_inl(x);
}
static inline int tu_hook(int x)
{
	return x + 20;
}

/*
 * check-name: llvm-multi-tu-preamble-static-fn-inline-callee
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-static-fn-inline-callee.inc backend/llvm-multi-tu-preamble-static-fn-inline-callee-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: define internal i32 @tu_hook(i32
 * check-output-contains: define internal i32 @tu_hook\\.[0-9][0-9]*(i32
 * check-output-pattern(2): define internal i32 @tu_hook
 * check-output-pattern(1): add i32 .*, 10$
 * check-output-pattern(1): add i32 .*, 20$
 * check-output-contains: define internal i32 @pre_a\\.[0-9][0-9]*(i32
 * check-output-contains: define internal i32 @pre_b\\.[0-9][0-9]*(i32
 * check-output-pattern(2): call i32 @tu_hook\\.[0-9][0-9]*(i32
 * check-output-excludes: declare i32 @tu_hook
 */
