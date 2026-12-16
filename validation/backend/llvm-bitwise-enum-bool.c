enum e_bool : bool { EB_0 = 0, EB_1 = 1 };
typedef enum e_bool __attribute__((bitwise)) bw_ebool;

static bw_ebool g_val = (__attribute__((force)) bw_ebool)2;

bw_ebool cast_to_bwb(int x)
{
	return (__attribute__((force)) bw_ebool)x;
}

int cast_from_bwb(bw_ebool b)
{
	return (__attribute__((force)) int)b;
}

bw_ebool load_global_bwb(void)
{
	return g_val;
}

/*
 * check-name: llvm-bitwise-enum-bool
 * check-command: sparse-llvm-dis --arch=x86_64 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_val = private global i1 true
 * check-output-contains: define i1 @cast_to_bwb(i32
 * check-output-contains: icmp ne i32 %ARG1\\., 0$
 * check-output-contains: define i32 @cast_from_bwb(i1
 * check-output-contains: define i1 @load_global_bwb()
 *
 * check-error-start
backend/llvm-bitwise-enum-bool.c:4:58: warning: odd constant _Bool cast (2 becomes 1)
 * check-error-end
 */
