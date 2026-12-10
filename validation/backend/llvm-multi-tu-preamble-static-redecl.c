/*
 * A static object defined in an -include preamble keeps its initializer in
 * every translation unit, also if it is referenced through a preamble or
 * translation unit declaration without initializer.
 */
static int s;

int f2(void)
{
	return s + *p;
}

/*
 * check-name: llvm-multi-tu-preamble-static-redecl
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-static-redecl.inc backend/llvm-multi-tu-preamble-static-redecl-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): @s[.0-9]* = private global i32 10,
 * check-output-pattern(2): @t[.0-9]* = private global i32 30,
 * check-output-contains: @p\\.[0-9][0-9]* = private global ptr @t\\.[0-9][0-9]*,
 * check-output-excludes: private global i32 0,
 */
