/*
 * Initializing a global of an invalid struct type that contains itself by
 * value, directly, through an array or through another struct, must fall
 * back to the "can't initialize type" warning instead of recursing forever.
 */

struct s {
	struct s s;
	int x;
};
struct s g_s = { .x = 1 };
struct s g_s_pos = { { 0 }, 1 };

struct arr {
	struct arr a[2];
	int x;
};
struct arr g_arr = { .x = 1 };

struct b;
struct a {
	struct b b;
	int a;
};
struct b {
	struct a a;
	int b;
};
struct a g_a = { .a = 1 };

struct bf {
	struct bf s;
	int x : 3;
};
struct bf g_bf = { .x = 1 };

/*
 * check-name: llvm-struct-init-cycle
 * check-command: sparse-llvm-dis -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: source_filename = "sparse"
 * check-error-start
backend/llvm-struct-init-cycle.c:11:16: warning: can't initialize type: struct s [addressable] [toplevel] g_s
backend/llvm-struct-init-cycle.c:12:20: warning: can't initialize type: struct s [addressable] [toplevel] g_s_pos
backend/llvm-struct-init-cycle.c:18:20: warning: can't initialize type: struct arr [addressable] [toplevel] g_arr
backend/llvm-struct-init-cycle.c:29:16: warning: can't initialize type: struct a [addressable] [toplevel] g_a
backend/llvm-struct-init-cycle.c:35:18: warning: can't initialize type: struct bf [addressable] [toplevel] g_bf
 * check-error-end
 */
