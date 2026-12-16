/*
 * Regression test for reduced-alignment typedefs of typeof(...) expressions:
 * alignment-overriding typedefs must keep their explicit alignment across
 * variables, pointers, arrays, functions, aliases, typeof(), and structs,
 * while non-typedef member reductions must still keep base alignment.
 */
typedef __attribute__((aligned(16))) int a16;
a16 g;

typedef typeof(g) __attribute__((aligned(4))) td_4;
typedef __attribute__((aligned(4))) typeof(g) td_4_pre;
typedef td_4 td_alias;
typedef td_4 __attribute__((aligned(8))) td_8;
typedef td_4 __attribute__((aligned(2))) td_2;
typedef td_2 __attribute__((aligned(8))) td_2_8;
typedef td_2 td_2_alias;

td_4 v4;
td_4 *p_4;
typedef td_4 *ptr_td_4;
ptr_td_4 pp_4;
td_4 arr_4[2];
td_4 (*p_arr_4)[2];
td_4 fn_4(void);

struct M { char c; td_4 m; };
struct M2 { char c; td_2 m; };
struct M_attr2 { char c; td_4 __attribute__((aligned(2))) m; };
struct M_orig { char c; a16 m __attribute__((aligned(4))); };
struct M_typeof_g { char c; typeof(g) __attribute__((aligned(4))) m; };
struct M_typeof_td4 { char c; typeof(td_4) m; };
struct M_typeof_td4_2 { char c; typeof(td_4) __attribute__((aligned(2))) m; };
struct M_typeof_expr { char c; typeof(typeof(g) __attribute__((aligned(4)))) m; };
struct M_typeof_unqual { char c; typeof_unqual(td_4) m; };

_Static_assert(_Alignof(td_4) == 4, "td_4");
_Static_assert(_Alignof(td_4_pre) == 4, "td_4_pre");
_Static_assert(_Alignof(td_alias) == 4, "td_alias");
_Static_assert(_Alignof(td_8) == 8, "td_8");
_Static_assert(_Alignof(td_2) == 2, "td_2");
_Static_assert(_Alignof(td_2_8) == 8, "td_2_8");
_Static_assert(_Alignof(td_2_alias) == 2, "td_2_alias");
_Static_assert(_Alignof(v4) == 4, "v4");
_Static_assert(_Alignof(*p_4) == 4, "*p_4");
_Static_assert(_Alignof(*pp_4) == 4, "*pp_4");
_Static_assert(_Alignof(*((td_4 *)0)) == 4, "cast *td_4");
_Static_assert(_Alignof(arr_4) == 4, "arr_4");
_Static_assert(_Alignof(*p_arr_4) == 4, "*p_arr_4");
_Static_assert(_Alignof(fn_4()) == 4, "fn_4");
_Static_assert(_Alignof(typeof(td_4)) == 4, "typeof(td_4)");
_Static_assert(_Alignof(typeof_unqual(td_4)) == 4, "typeof_unqual(td_4)");
_Static_assert(_Alignof(typeof(v4)) == 4, "typeof(v4)");
_Static_assert(_Alignof(typeof(*p_4)) == 4, "typeof(*p_4)");
_Static_assert(_Alignof(struct M) == 4 && __builtin_offsetof(struct M, m) == 4, "M");
_Static_assert(_Alignof(struct M2) == 2 && __builtin_offsetof(struct M2, m) == 2, "M2");
_Static_assert(_Alignof(struct M_attr2) == 4, "M_attr2");
_Static_assert(_Alignof(struct M_orig) == 16 && __builtin_offsetof(struct M_orig, m) == 16, "M_orig");
_Static_assert(_Alignof(struct M_typeof_g) == 16, "M_typeof_g");
_Static_assert(_Alignof(struct M_typeof_td4) == 4, "M_typeof_td4");
_Static_assert(_Alignof(struct M_typeof_td4_2) == 4, "M_typeof_td4_2");
_Static_assert(_Alignof(struct M_typeof_expr) == 4, "M_typeof_expr");
_Static_assert(_Alignof(struct M_typeof_unqual) == 4, "M_typeof_unqual");

td_4 v4_2 __attribute__((aligned(2)));
_Static_assert(_Alignof(v4_2) == 2, "v4_2");
_Static_assert(_Alignof(typeof(v4_2)) == 4, "typeof(v4_2)");

void test_fn(td_4 p)
{
	auto a4 = v4;
	_Static_assert(_Alignof(p) == 4, "proto p");
	_Static_assert(_Alignof(a4) == 4, "auto a4");
	(void)a4;
}

/*
 * check-name: typeof-typedef-aligned-reduce
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
