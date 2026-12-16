/*
 * typeof() / typeof_unqual() and __builtin_has_attribute() must preserve
 * aligned and unused attributes on aligned array typedefs and array objects,
 * while keeping direct object-level aligned arrays unpropagated through typeof.
 */
typedef __int128 __attribute__((aligned(4))) B4[4];
B4 b;
typeof(B4) y_tn;
typeof(b) y_expr;
typeof_unqual(B4) yu_tn;
typeof_unqual(b) yu_expr;
B4 m[2];
B4 *p;
typeof(B4) tm[2];
static typeof(B4 __attribute__((unused))) u_arr;
__int128 __attribute__((aligned(32))) direct_arr[4];

static_assert(__builtin_has_attribute(typeof(B4), aligned) == 1);
static_assert(__builtin_has_attribute(y_tn, aligned) == 1);
static_assert(__builtin_has_attribute(typeof(b), aligned) == 1);
static_assert(__builtin_has_attribute(y_expr, aligned) == 1);
static_assert(__builtin_has_attribute(typeof_unqual(B4), aligned) == 1);
static_assert(__builtin_has_attribute(yu_tn, aligned) == 1);
static_assert(__builtin_has_attribute(typeof_unqual(b), aligned) == 1);
static_assert(__builtin_has_attribute(yu_expr, aligned) == 1);
static_assert(__builtin_has_attribute(m[0], aligned) == 1);
static_assert(__builtin_has_attribute(typeof(m[0]), aligned) == 1);
static_assert(__builtin_has_attribute(typeof(*p), aligned) == 1);
static_assert(__builtin_has_attribute(tm, aligned) == 1);
static_assert(__builtin_has_attribute(tm[0], aligned) == 1);
static_assert(__builtin_has_attribute(u_arr, unused) == 1);
static_assert(__builtin_has_attribute(typeof(direct_arr), aligned) == 0);

/*
 * check-name: typeof-aligned-array-has-attr
 * check-command: sparse -m64 -std=c23 -Wno-decl $file
 */
