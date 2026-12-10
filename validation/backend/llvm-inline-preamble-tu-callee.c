/*
 * A preamble static inline function that calls a static function that is
 * only defined (as a static inline function) in the first translation unit
 * must be emitted for that translation unit and must not call an undefined
 * function. Function pointer equality with preamble references must hold.
 */
static inline int tu_hook(int x)
{
	return x + 10;
}

int call_eager(int x)
{
	return ((int (*)(int))hook_leaf)(x);
}

int same_leaf(void)
{
	return pre_get() == get_leaf();
}

/*
 * check-name: llvm-inline-preamble-tu-callee
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-inline-preamble-tu-callee.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): define internal i32 @hook_leaf(
 * check-output-contains: add i32 %ARG1\\., 11
 * check-output-contains: icmp eq \\(i8\\* .*, bitcast (.* @hook_leaf to i8\\*)\\|ptr .*, @hook_leaf\\)$
 * check-output-excludes: call i32 @tu_hook(
 * check-output-excludes: @hook_leaf\\.
 */
