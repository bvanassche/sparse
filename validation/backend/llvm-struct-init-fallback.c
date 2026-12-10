/*
 * Struct initializers with unsupported layouts (unions initialized with
 * floats, arrays of bitfield structs, packed structs, and over-aligned
 * fields) must warn and fall back cleanly instead of crashing or emitting
 * wrong byte layouts.
 */
struct ok_s {
	int v;
};
static struct ok_s g_ok = { 1 };

struct uf {
	union {
		double d;
		long b;
	} u;
	int c;
};
static struct uf g_uf = { { .d = 1.5 }, 2 };

struct auf {
	union {
		float f;
		int a;
	};
	int c;
};
static struct auf g_auf = { .f = 1.5f, .c = 2 };

void *get_uf_cl(void)
{
	return &(static struct uf){ { .d = 1.5 }, 2 };
}

struct bf {
	int a:3, b:5;
};
struct bf_arr {
	struct bf arr[2];
	int z;
};
static struct bf_arr g_bfa = { .z = 42 };

struct __attribute__((packed)) pk_s {
	char a;
	long b;
};
static struct pk_s g_pk = { 1, 2 };

struct fal_s {
	char a;
	int b __attribute__((aligned(16)));
};
static struct fal_s g_fal = { 1, 2 };

/*
 * check-name: llvm-struct-init-fallback
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_ok = private global %struct\\.ok_s { i32 1 }
 * check-output-excludes: @g_uf =
 * check-output-excludes: @g_auf =
 * check-output-excludes: @g_bfa =
 * check-output-excludes: @g_pk =
 * check-output-excludes: @g_fal =
 * check-error-start
backend/llvm-struct-init-fallback.c:19:25: warning: can't initialize type: struct uf static [toplevel] g_uf
backend/llvm-struct-init-fallback.c:28:27: warning: can't initialize type: struct auf static [toplevel] g_auf
backend/llvm-struct-init-fallback.c:32:35: warning: can't initialize type: struct uf static [addressable]
backend/llvm-struct-init-fallback.c:42:30: warning: can't initialize type: struct bf_arr static [toplevel] g_bfa
backend/llvm-struct-init-fallback.c:48:27: warning: can't initialize type: struct pk_s static [toplevel] g_pk
backend/llvm-struct-init-fallback.c:54:29: warning: can't initialize type: struct fal_s static [toplevel] g_fal
 * check-error-end
 */
