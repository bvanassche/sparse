/*
 * Verify that sparse-llvm computes element counts using byte-aligned element
 * stride for _Bool arrays (1-bit type with 1-byte array stride) and emits
 * zero-length LLVM arrays for flexible and unsized array members.
 */
_Bool g_bool[4];
_Bool g_bool2d[2][3];

struct s_bool {
	int n;
	_Bool flags[3];
};

struct s_bool g_sbool;

struct flex_int {
	int n;
	int data[];
};

struct flex_bool {
	int n;
	_Bool data[];
};

extern struct flex_int g_fi;
extern struct flex_bool g_fb;
extern _Bool g_ext_bool[];

int use_all(void)
{
	return g_bool[0] + g_bool2d[0][0] + g_sbool.flags[0] +
	       g_fi.n + g_fb.n + g_ext_bool[0];
}

/*
 * check-name: llvm-array-bool-flex
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: %struct\\.s_bool = type { i32, \\[3 x i1\\] }
 * check-output-contains: %struct\\.flex_int = type { i32, \\[0 x i32\\] }
 * check-output-contains: %struct\\.flex_bool = type { i32, \\[0 x i1\\] }
 * check-output-contains: @g_bool = global \\[4 x i1\\] zeroinitializer
 * check-output-contains: @g_bool2d = global \\[2 x \\[3 x i1\\]\\] zeroinitializer
 * check-output-contains: @g_ext_bool = external global \\[0 x i1\\]
 * check-output-excludes: 4294967295
 */
