/*
 * Shallow-cloning a cached SYM_FN in merge_composite_type() must clear ->aux
 * so TU2 calls through a composite function pointer do not reuse TU1's
 * cached zero-argument LLVM function type.
 */
extern int g(int, int);

int use2(int c)
{
	return (c ? f : g)(1, 2);
}

/*
 * check-name: llvm-preamble-fn-aux-merge
 * check-command: sparse-llvm-dis -std=gnu17 -Wno-decl -include backend/llvm-preamble-fn-aux-merge.inc backend/llvm-preamble-fn-aux-merge-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: call i32 %.*(i32 1, i32 2)
 */
