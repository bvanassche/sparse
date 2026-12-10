/*
 * Uncalled preamble static inline functions with parse-time references to
 * dead auto / constexpr locals inside unevaluated statement expressions must
 * not permanently freeze aggregate layouts across translation units.
 */
enum e_pre_stmt : unsigned char { EPRE1 = 1 } __attribute__((aligned(16)));
enum e_pre_ce : unsigned char { EPRE2 = 1 } __attribute__((aligned(16)));

_Static_assert(_Alignof(struct box_pre_stmt) == 16 && sizeof(struct box_pre_stmt) == 32, "pre_stmt_auto");
_Static_assert(_Alignof(struct box_pre_ce) == 16 && sizeof(struct box_pre_ce) == 32, "pre_stmt_ce");

/*
 * check-name: reexam-init-freeze-uneval-stmt-include
 * check-command: sparse -std=gnu23 -Wno-decl -include ./reexam-init-freeze-uneval-stmt-include.inc $file
 */
