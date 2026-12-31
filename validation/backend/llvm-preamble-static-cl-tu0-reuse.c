int *tu1_use(void)
{
	return get_shared_cl();
}

/*
 * check-name: preamble static compound literal TU0 partner reuse in LLVM backend
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl -include backend/llvm-preamble-static-cl-tu0-reuse.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret ptr @\\.anon$
 * check-output-excludes: @\\.anon\\.
 */
