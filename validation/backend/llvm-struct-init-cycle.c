/*
 * Initializing a global of an invalid struct type that contains itself by
 * value, directly, through an array or through another struct, must not
 * make sparse-llvm recurse forever. Such a type is diagnosed by the front
 * end, so sparse-llvm stops before generating code.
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
 * check-command: sparse-llvm -Wno-decl $file
 * check-exit-value: 1
 *
 * check-error-start
backend/llvm-struct-init-cycle.c:9:18: error: field 's' has incomplete type 'struct s'
backend/llvm-struct-init-cycle.c:16:20: error: array type has incomplete element type 'struct arr'
backend/llvm-struct-init-cycle.c:27:18: error: field 'a' has incomplete type 'struct a'
backend/llvm-struct-init-cycle.c:33:19: error: field 's' has incomplete type 'struct bf'
 * check-error-end
 */
