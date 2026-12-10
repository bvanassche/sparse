/*
 * A static object defined in an -include preamble keeps its initializer in
 * every translation unit, also if it is referenced through a preamble or
 * translation unit declaration without initializer.
 */
static int s;

int f2(void)
{
	return b.other->v + a.other->v + s + *p;
}

/*
 * check-name: llvm-multi-tu-preamble-static-redecl
 * check-command: sparse-llvm-dis -Wno-decl -include backend/llvm-multi-tu-preamble-static-redecl.inc backend/llvm-multi-tu-preamble-static-redecl-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: @a = private global %struct\\.N { \\(%struct\\.N\\*\\|ptr\\) @b, i32 10 },
 * check-output-contains: @b = private global %struct\\.N { \\(%struct\\.N\\*\\|ptr\\) @a, i32 20 },
 * check-output-contains: @a\\.[0-9][0-9]* = private global %struct\\.N { \\(%struct\\.N\\*\\|ptr\\) @b\\.[0-9][0-9]*, i32 10 },
 * check-output-contains: @b\\.[0-9][0-9]* = private global %struct\\.N { \\(%struct\\.N\\*\\|ptr\\) @a\\.[0-9][0-9]*, i32 20 },
 * check-output-pattern(2): @s[.0-9]* = private global i32 10,
 * check-output-pattern(2): @t[.0-9]* = private global i32 30,
 * check-output-contains: @p\\.[0-9][0-9]* = private global \\(i32\\*\\|ptr\\) @t\\.[0-9][0-9]*,
 * check-output-excludes: zeroinitializer
 * check-output-excludes: private global i32 0,
 */
