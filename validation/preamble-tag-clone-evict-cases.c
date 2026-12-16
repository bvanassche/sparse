/*
 * preamble_tag_clone_examined() must evict cached preamble clones when:
 *  - a SYM_RESTRICT clone has collapsed to an examined SYM_NODE,
 *  - a SYM_TYPEOF initializer references an examined inner tag clone, or
 *  - a SYM_ARRAY array_size expression references an examined inner tag clone.
 */
enum __attribute__((bitwise)) E : unsigned short;
_Static_assert(_Alignof(bw_e) == 2, "initial bw_e align 2");
enum __attribute__((aligned(8))) E : unsigned short;
_Static_assert(_Alignof(bw_e) == 8, "re-cloned bw_e align 8");

struct Outer2 *p2;
_Static_assert(sizeof(struct Inner2) == 2, "initial Inner2 size 2");
enum __attribute__((aligned(16))) E2 : unsigned short;
_Static_assert(sizeof(struct Outer2) == 16, "re-cloned Outer2 size 16");

struct Outer3 *p3;
_Static_assert(sizeof(struct Inner3) == 2, "initial Inner3 size 2");
enum __attribute__((aligned(16))) E3 : unsigned short;
_Static_assert(sizeof(struct Outer3) == 16, "re-cloned Outer3 size 16");

/*
 * check-name: preamble-tag-clone-evict-cases
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-tag-clone-evict-cases.inc $file
 */
