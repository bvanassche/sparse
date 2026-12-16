enum __attribute__((noderef)) E : int { A = 1 };

enum E4 : int { A4 = 1 };
enum __attribute__((aligned(16))) E4 : int;
_Static_assert(_Alignof(enum E4) == 4, "E4");

/*
 * check-name: c23-enum-fixed-attr-redecl
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
