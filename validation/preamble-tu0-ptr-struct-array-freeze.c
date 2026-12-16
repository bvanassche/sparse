/*
 * TU0 definitions of pointers to structs or arrays whose sizes depend on a
 * preamble enum must freeze their typeof()/array dimensions against TU0's
 * enum E rather than re-resolving against TU1's later aligned(16) definition.
 */
enum E : unsigned char { E0 = 1 } __attribute__((aligned(16)));

_Static_assert(sizeof(*gp) == 1, "gp must freeze against TU0 enum E");
_Static_assert(sizeof(*ap) == 1, "ap must freeze against TU0 enum E");

/*
 * check-name: preamble-tu0-ptr-struct-array-freeze
 * check-command: sparse -std=gnu23 -Wno-decl -include ./preamble-tu0-ptr-struct-array-freeze.inc $file
 */
