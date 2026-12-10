/*
 * A preamble static inline function already emitted for the shared preamble
 * of TU1 must not be duplicated when TU1 accesses it again (either via late
 * inline expansion or via eager replay), so function-pointer equality with
 * preamble references holds.
 */
static int tu_hook(int x)
{
	return x + 10;
}

int tu1_late(void)
{
	return pre_get() == get_leaf();
}

int tu1_eager(void)
{
	return pre_get_hook() == hook_leaf;
}

/*
 * check-name: llvm-inline-preamble-shared-tu1
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-inline-preamble-shared-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): define internal i32 @leaf()
 * check-output-pattern(1): define internal i32 @hook_leaf(
 * check-output-contains: icmp eq \\(i8\\* .*, bitcast (.* @leaf to i8\\*)\\|ptr .*, @leaf\\)$
 * check-output-contains: icmp eq \\(i8\\* .*, bitcast (.* @hook_leaf to i8\\*)\\|ptr .*, @hook_leaf\\)$
 * check-output-excludes: @leaf\\.
 * check-output-excludes: @hook_leaf\\.
 */
