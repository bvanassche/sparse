enum __attribute__((aligned(16))) G : unsigned char;
enum __attribute__((bitwise, aligned(16))) E : unsigned long long;

f_t *p1;
bw_t b1;
f_t a_c1;

_Static_assert(_Alignof(b1) == 16, "tu1 bw_t align");
_Static_assert(_Alignof(a_c1) == 16, "tu1 collapsed fouled align");

/*
 * check-name: preamble-fouled-collapse-align
 * check-command: sparse -std=gnu23 -Wno-decl -include preamble-fouled-collapse-align.inc preamble-fouled-collapse-align-tu0.inc $file
 */
