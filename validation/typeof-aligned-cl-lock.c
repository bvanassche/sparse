typedef int __attribute__((aligned(8))) a8_t;
typedef int __attribute__((aligned(2))) a2_t;

a8_t __attribute__((aligned(2))) g_v1;
typeof(a8_t) __attribute__((aligned(2))) g_v2;
a2_t __attribute__((aligned(8))) g_v3;

_Static_assert(_Alignof(g_v1) == 2, "v1");
_Static_assert(_Alignof(g_v2) == 2, "v2");
_Static_assert(_Alignof(g_v3) == 8, "v3");
_Static_assert(_Alignof(typeof(int __attribute__((aligned(16))))) == 16, "direct");
_Static_assert(_Alignof(typeof(a8_t) __attribute__((aligned(2)))) == 2, "td8_a2");
_Static_assert(_Alignof(typeof(a2_t) __attribute__((aligned(8)))) == 8, "td2_a8");
_Static_assert(_Alignof((a8_t __attribute__((aligned(2)))){ 0 }) == 2, "cl_a8_a2");
_Static_assert(_Alignof(typeof((a8_t __attribute__((aligned(2)))){ 0 })) == 2, "typeof_cl_a8_a2");
_Static_assert(_Alignof(typeof((a8_t){ 0 })) == 8, "typeof_cl_a8");

/*
 * check-name: typeof-aligned-cl-lock
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
