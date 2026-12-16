/*
 * Completing incomplete-enum globals and function declarations at TU
 * boundaries (before reset_tu_preamble_enums() reverts a TU1 bitwise enum
 * definition) ensures external globals and prototypes keep their completed
 * 64-bit LLVM types across TU2.
 */
int dummy2(void)
{
	return 0;
}

/*
 * check-name: llvm-preamble-bitwise-enum-tu1-tu2
 * check-command: sparse-llvm-dis --arch=x86_64 -Wno-decl -include backend/llvm-preamble-bitwise-enum-tu1-tu2.inc backend/llvm-preamble-bitwise-enum-tu1-tu2-tu1.inc $file
 * check-output-ignore
 * check-output-contains: @ext_e = external global i64
 * check-output-contains: declare i64 @ext_fn(i64)
 * check-output-excludes: @ext_e = external global i32
 * check-output-excludes: declare i32 @ext_fn(i32)
 */
