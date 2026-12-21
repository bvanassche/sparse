/*
 * Preamble tentative, static, and referenced extern globals whose types
 * involve an incomplete enum must be upgraded to the completed enum's size
 * and alignment once a later translation unit completes the enum.
 */
enum E {
	E_BIG = 1LL << 40,
};

void write_globals(void)
{
	ea[0] = E_BIG;
	ea[1] = E_BIG + 1;
	g_e = E_BIG + 2;
	def_s.x = E_BIG + 3;
	def_u.x = E_BIG + 4;
	sea[0] = E_BIG + 5;
	sg_e = E_BIG + 6;
	sdef_s.x = E_BIG + 7;
	sdef_u.x = E_BIG + 8;
}

long long read_externs(void)
{
	return (long long)ext_e + (long long)ext_ea[1];
}

/*
 * check-name: llvm-preamble-enum-globals
 * check-command: sparse-llvm-dis -m64 -std=gnu23 -Wno-decl -include backend/llvm-preamble-enum-globals.inc $file
 *
 * check-output-ignore
 * check-output-contains: @ea = global \\[2 x i64\\] zeroinitializer, align 8
 * check-output-contains: @g_e = global i64 0, align 8
 * check-output-contains: @def_s = global %struct\.S zeroinitializer, align 8
 * check-output-contains: @def_u = global %union\.U zeroinitializer, align 8
 * check-output-contains: @sea = private global \\[2 x i64\\] zeroinitializer, align 8
 * check-output-contains: @sg_e = private global i64 0, align 8
 * check-output-contains: @sdef_s = private global %struct\.S zeroinitializer, align 8
 * check-output-contains: @sdef_u = private global %union\.U zeroinitializer, align 8
 * check-output-contains: @ext_e = external global i64, align 8
 * check-output-contains: @ext_ea = external global \\[2 x i64\\], align 8
 * check-output-excludes: \\[0 x i32\\]
 * check-output-excludes: global i32 0
 */
