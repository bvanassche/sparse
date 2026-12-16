enum __attribute__((aligned(16))) E : unsigned char;

my_e x1;

_Static_assert(_Alignof(enum E) == 16, "enum E align");
_Static_assert(_Alignof(my_e) == 16, "my_e align");
_Static_assert(_Alignof(x1) == 16, "x1 align");

/*
 * check-name: preamble-dup-typedef-enum-align
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-dup-typedef-enum-align.inc preamble-dup-typedef-enum-align-tu0.inc $file
 */
