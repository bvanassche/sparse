/*
 * Wide-string fallback globals inside preamble static compound literals must
 * be interned as constants with wchar_t alignment so preamble and TU uses
 * share the same static compound literal global.
 */
const struct S *tu0_ws(void)
{
	return get_ws();
}

/*
 * check-name: llvm-preamble-static-cl-wide-string
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include backend/llvm-preamble-static-cl-wide-string.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): = private constant %struct\\.S { ptr @\\.anon\\.[0-9][0-9]* }
 * check-output-pattern(1): = private constant \\[3 x i32\\] zeroinitializer, align 4
 * check-output-pattern(2): ret ptr @\\.anon$
 * check-error-ignore
 */
