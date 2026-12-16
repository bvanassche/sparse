/*
 * When a sized static preamble array fails initializer conversion and is
 * referenced in TU2 through an unsized declaration in its same_decl_chain,
 * the fallback must emit the sized [2 x %union.U] global instead of
 * emitting ptr null or [0 x %union.U].
 */
union U *u2(void)
{
	return p_pre ? p_pre : get_arr();
}

/*
 * check-name: llvm-failed-static-chain-tu
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include backend/llvm-failed-static-chain-tu.inc backend/llvm-failed-static-chain-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): private global \\[2 x %union\\.U\\] zeroinitializer
 * check-output-excludes: private global ptr null
 * check-output-excludes: \\[0 x %union\\.U\\]
 * check-error-start
command-line: note: in included file (through builtin):
backend/llvm-failed-static-chain-tu.inc:8:25: warning: can't initialize type: union U static [addressable] [toplevel] arr[2]
 * check-error-end
 */
