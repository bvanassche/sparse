/*
 * Self-referential deferred typeof(typeof(...)) struct members must not loop
 * infinitely in dissect.c:examine_sym_node().
 */
struct S;
static inline int h(void)
{
	return 0;
}
struct S {
	typeof(typeof(((struct S *)0)->a + h())) a;
};
struct S g;

struct S_arr {
	typeof(typeof(char[sizeof(((struct S_arr *)0)->a) + sizeof(typeof(&h))])) a;
};
struct S_arr g_arr;

struct S_bf {
	typeof(typeof(((struct S_bf *)0)->a + h())) a : 3;
};
struct S_bf g_bf;

struct S_bw {
	typeof(typeof(((struct S_bw *)0)->b)) __attribute__((bitwise)) b;
};
struct S_bw g_bw;

struct S_ptr {
	typeof(typeof(((struct S_ptr *)0)->p)) *p;
};
struct S_ptr g_ptr;

struct S_arr2 {
	typeof(typeof(((struct S_arr2 *)0)->a)) a[2];
};
struct S_arr2 g_arr2;

struct S_fn {
	typeof(typeof(((struct S_fn *)0)->f)) (*f)(void);
};
struct S_fn g_fn;

struct S_mut {
	typeof(typeof(((struct S_mut *)0)->b)) *a;
	typeof(typeof(((struct S_mut *)0)->a)) *b;
};
struct S_mut g_mut;

typedef int ********deep_p8;
typedef deep_p8 ********deep_p16;
typedef deep_p16 ********deep_p24;
typedef deep_p24 ********deep_p32;
typedef deep_p32 ********deep_p40;
typedef deep_p40 ********deep_p48;
typedef deep_p48 ********deep_p56;
typedef deep_p56 ********deep_p64;
typedef deep_p64 **deep_p66;
static deep_p66 g_deep_x;
static typeof(g_deep_x) g_deep_y;

/*
 * check-name: typeof-nested-dissect-cycle
 * check-command: test-dissect -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: def[[:space:]]*s S
 * check-output-contains: def[[:space:]]*v g
 * check-output-contains: def[[:space:]]*s S_arr
 * check-output-contains: def[[:space:]]*v g_arr
 * check-output-contains: def[[:space:]]*s S_bf
 * check-output-contains: def[[:space:]]*s S_bw
 * check-output-contains: def[[:space:]]*s S_ptr
 * check-output-contains: def[[:space:]]*s S_arr2
 * check-output-contains: def[[:space:]]*s S_fn
 * check-output-contains: def[[:space:]]*s S_mut
 * check-output-contains: def[[:space:]]*v g_deep_y
 * check-output-excludes: g_deep_.*bad type
 */
