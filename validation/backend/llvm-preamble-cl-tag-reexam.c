/*
 * When a preamble inline function contains a static compound literal referencing
 * a struct whose member enum type is only completed in a later translation unit,
 * cloning its unevaluated initializer allows the later TU to re-examine the
 * struct layout after enum completion.
 */
enum e_tag { E_BIG = 1ULL << 40 };

unsigned long tu2_box(void)
{
	return box_off();
}

/*
 * check-name: llvm-preamble-cl-tag-reexam
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-cl-tag-reexam.inc backend/llvm-preamble-cl-tag-reexam-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.tag_box = type { i8, i64 }
 * check-output-contains: = private global %struct\\.tag_box { i8 1, i64 0 }, align 8
 */
