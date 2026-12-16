enum __attribute__((aligned(16))) E2 : int;
_Static_assert(_Alignof(enum E2) == 16, "E2 align 16");

enum __attribute__((aligned(8))) E7 : int;
enum __attribute__((aligned(16))) E7 : int;
_Static_assert(_Alignof(enum E7) == 16, "E7 align 16");

/*
 * check-name: c23-enum-fixed-fwd-align
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
