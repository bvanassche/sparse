/*
 * Preamble static inline functions referenced from preamble static helpers or
 * static globals must be shared with TU1's preamble copy (no duplicate in TU1)
 * while still emitting a distinct per-TU copy shared across TU2's references.
 */
static int s = 2;

int tu2_a(void)
{
	return pre_get() == get_leaf();
}

int tu2_b(void)
{
	return pre_p == get_leaf();
}

int tu2_s(void)
{
	return pre_get_s() == leaf_s;
}

/*
 * check-name: llvm-multi-tu-preamble-inline-shared
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-inline-shared.inc backend/llvm-multi-tu-preamble-inline-shared-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): define internal i32 @leaf[.0-9]*()
 * check-output-pattern(2): define internal i32 @leaf_s[.0-9]*()
 * check-output-pattern(2): icmp eq \\(i8\\* .*, bitcast (.* @leaf to i8\\*)\\|ptr .*, @leaf\\)$
 * check-output-pattern(2): icmp eq \\(i8\\* .*, bitcast (.* @leaf\\.[0-9][0-9]* to i8\\*)\\|ptr .*, @leaf\\.[0-9][0-9]*\\)$
 * check-output-contains: icmp eq \\(i8\\* .*, bitcast (.* @leaf_s to i8\\*)\\|ptr .*, @leaf_s\\)$
 * check-output-contains: icmp eq \\(i8\\* .*, bitcast (.* @leaf_s\\.[0-9][0-9]* to i8\\*)\\|ptr .*, @leaf_s\\.[0-9][0-9]*\\)$
 * check-output-contains: @pre_p = private global \\(.*\\*\\|ptr\\) @leaf,
 * check-output-contains: @pre_p\\.[0-9][0-9]* = private global \\(.*\\*\\|ptr\\) @leaf\\.[0-9][0-9]*,
 * check-output-contains: @s = private global i32 1,
 * check-output-contains: @s\\.[0-9][0-9]* = private global i32 2,
 * check-output-excludes: ^declare
 */
