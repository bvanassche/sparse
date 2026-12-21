enum E {
	E_BIG = 1LL << 40,
};

enum E g_x = E_BIG;

enum E ext_fn(enum E v)
{
	return v;
}

/*
 * check-name: llvm-preamble-enum-block-extern-uaf
 * check-command: sparse-llvm-dis -Wno-decl -include ./backend/llvm-preamble-enum-block-extern-uaf.inc ./backend/llvm-preamble-enum-block-extern-uaf-a.inc $file
 * check-output-ignore
 * check-output-contains: @g_shared = external global i64, align 8
 * check-output-contains: @g_x = global i64 1099511627776, align 8
 * check-output-contains: define i64 @ext_fn(i64 %ARG1\\.)
 */
