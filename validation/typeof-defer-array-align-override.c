typedef _Float128 f128_a4[2] __attribute__((aligned(4)));
struct fwd_d3;
typedef typeof(((struct fwd_d3 *)0)->arr) DeferA4;
typedef typeof(((struct fwd_d3 *)0)->arr) DeferA4_4 __attribute__((aligned(4)));
typedef typeof(((struct fwd_d3 *)0)->arr) A4d_ptr;

struct fwd_d3 {
	f128_a4 arr;
};

typedef typeof(DeferA4 __attribute__((aligned(8)))) T_defer_8;
typedef typeof(DeferA4_4 __attribute__((aligned(8)))) T_defer4_8;
typedef typeof(A4d_ptr __attribute__((aligned(8)))) T_ptr_8;

_Static_assert(_Alignof(f128_a4) == 4, "base == 4");
_Static_assert(_Alignof(T_defer_8) == 8, "defer_8 == 8");
_Static_assert(_Alignof(T_defer4_8) == 8, "defer4_8 == 8");
_Static_assert(_Alignof(T_ptr_8) == 8, "ptr_8 == 8");

/*
 * check-name: typeof-defer-array-align-override
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
