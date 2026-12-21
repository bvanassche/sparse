int dummy_b(void)
{
	return 0;
}

/*
 * check-name: llvm-preamble-enum-static-multi-tu
 * check-command: sparse-llvm-dis -Wno-decl -include ./backend/llvm-preamble-enum-static-multi-tu.inc ./backend/llvm-preamble-enum-static-multi-tu-a.inc $file
 * check-output-ignore
 * check-output-contains: @sg = private global i64 0, align 8
 * check-output-excludes: @sg = private global i32 0
 */
