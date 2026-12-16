/*
 * Shallow-cloning a cached SYM_FN in strip_kr_fn_type() must clear ->aux so
 * typeof(kr) in TU2 does not reuse TU1's 2-argument LLVM function type.
 */
typeof(kr) g;

int use2(void)
{
	return g();
}

/*
 * check-name: llvm-preamble-kr-fn-aux
 * check-command: sparse-llvm-dis -std=gnu17 -Wno-decl -Wno-old-style-definition -include backend/llvm-preamble-kr-fn-aux.inc backend/llvm-preamble-kr-fn-aux-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: call i32 @g()
 */
