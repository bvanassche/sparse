struct uf {
	union {
		double d;
		long b;
	} u;
	int c;
};

struct uf g_nonstatic_fail = { { .d = 1.5 }, 2 };
static struct uf g_static_fail_used = { { .d = 1.5 }, 2 };
static struct uf g_static_fail_unused = { { .d = 1.5 }, 2 };

const void *ref_failed_globals(void)
{
	return &g_static_fail_used;
}

/*
 * check-name: llvm-struct-init-fallback-ref
 * check-command: sparse-llvm-dis -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: @g_nonstatic_fail = global %struct\\.uf zeroinitializer
 * check-output-contains: @g_static_fail_used = private global %struct\\.uf zeroinitializer
 * check-output-excludes: @g_static_fail_unused =
 * check-output-excludes: external global
 * check-error-start
backend/llvm-struct-init-fallback-ref.c:9:30: warning: can't initialize type: struct uf [addressable] [toplevel] g_nonstatic_fail
backend/llvm-struct-init-fallback-ref.c:10:39: warning: can't initialize type: struct uf static [addressable] [toplevel] g_static_fail_used
backend/llvm-struct-init-fallback-ref.c:11:41: warning: can't initialize type: struct uf static [toplevel] g_static_fail_unused
 * check-error-end
 */
