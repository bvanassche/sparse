typedef int __attribute__((aligned(8))) a8_int_t;
typedef int __attribute__((aligned(4))) a4_int_t;
typedef short __attribute__((aligned(4))) a4_short_t;
typedef short __attribute__((aligned(2))) a2_short_t;
typedef long long __attribute__((aligned(2))) a2_ll_t;

extern a8_int_t g_a8;
extern a4_int_t g_a4;
extern a2_ll_t g_a2ll;

struct bf_typedef_align {
	char c0;
	typeof(g_a8) bf_a8 : 3;
	char after_a8;
	typeof(*(a8_int_t *)0) bf_deref_a8 : 3;
	char after_da8;
	typeof(g_a4) bf_a4 : 3;
	char after_a4;
	a4_short_t bf_a4s : 3;
	char after_a4s;
	a2_short_t bf_a2s : 3;
	char after_a2s;
	typeof(g_a2ll) bf_a2ll : 3;
	char after_a2ll;
};

_Static_assert(__builtin_offsetof(struct bf_typedef_align, after_a8) == 9, "typeof a8");
_Static_assert(__builtin_offsetof(struct bf_typedef_align, after_da8) == 17, "deref a8");
_Static_assert(__builtin_offsetof(struct bf_typedef_align, after_a4) == 19, "typeof a4");
_Static_assert(__builtin_offsetof(struct bf_typedef_align, after_a4s) == 21, "a4_short");
_Static_assert(__builtin_offsetof(struct bf_typedef_align, after_a2s) == 23, "a2_short");
_Static_assert(__builtin_offsetof(struct bf_typedef_align, after_a2ll) == 25, "typeof a2_ll");
_Static_assert(sizeof(struct bf_typedef_align) == 32, "sizeof");

/*
 * check-name: bitfield-typedef-align-reduce
 * check-command: sparse -m64 -std=gnu23 -Wno-decl $file
 */
