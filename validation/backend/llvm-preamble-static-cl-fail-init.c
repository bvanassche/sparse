const void *tu1_uf(void)
{
	return get_uf_cl();
}

/*
 * check-name: llvm-preamble-static-cl-fail-init
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include backend/llvm-preamble-static-cl-fail-init.inc $file
 *
 * check-output-ignore
 * check-output-contains: @0 = private constant %struct\\.uf zeroinitializer
 * check-output-contains: @1 = private constant %struct\\.uf zeroinitializer
 * check-output-contains: ret ptr @0
 * check-output-contains: ret ptr @1
 * check-error-start
command-line: note: in included file (through builtin):
backend/llvm-preamble-static-cl-fail-init.inc:11:41: warning: can't initialize type: struct uf static const [addressable]
backend/llvm-preamble-static-cl-fail-init.c: note: in included file (through builtin):
backend/llvm-preamble-static-cl-fail-init.inc:11:41: warning: can't initialize type: struct uf static const [addressable]
 * check-error-end
 */
