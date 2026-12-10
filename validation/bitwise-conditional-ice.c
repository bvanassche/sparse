typedef unsigned int __attribute__((bitwise)) be32;

_Static_assert((1 ? (be32)0 : (be32)1) == (be32)0, "bitwise conditional ICE");

/*
 * check-name: bitwise-conditional-ice
 * check-command: sparse -std=gnu23 -Wconstexpr-not-const -Wno-bitwise -Wno-decl $file
 */
