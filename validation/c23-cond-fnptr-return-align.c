/*
 * Conditional expressions selecting between function pointers with distinct
 * return typedef alignments must not over-align the composite return type.
 */
typedef int i4 __attribute__((aligned(4)));
typedef int i32 __attribute__((aligned(32)));

extern i4 get_f4(void);
extern i32 get_f32(void);

_Static_assert(_Alignof((1 ? get_f4 : get_f32)()) == 4, "");
_Static_assert(_Alignof((1 ? get_f32 : get_f4)()) == 4, "");
_Static_assert(_Alignof((1 ? get_f32 : get_f32)()) == 32, "");

/*
 * check-name: c23-cond-fnptr-return-align
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
