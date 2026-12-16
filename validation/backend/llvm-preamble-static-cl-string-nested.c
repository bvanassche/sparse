/*
 * Static compound literals in an -include preamble containing string literals
 * and nested static compound literals must intern anonymous string globals
 * as constants so preamble and TU clones share the same LLVM globals.
 */
const struct Outer *tu1_fn(void)
{
	return get_outer();
}

/*
 * check-name: llvm-preamble-static-cl-string-nested
 * check-command: sparse-llvm-dis -m64 -Wno-decl -include backend/llvm-preamble-static-cl-string-nested.inc $file
 *
 * check-output-ignore
 * check-output-pattern(1): = private constant %struct\\.Outer
 * check-output-pattern(1): = private constant %struct\\.Inner
 * check-output-pattern(1): c"nested\\\\00"
 * check-output-pattern(1): c"hello\\\\00"
 */
