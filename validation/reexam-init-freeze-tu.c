/*
 * Initializing a TU1-local aggregate (via a braced initializer or struct copy)
 * must not leak its layout freeze onto a shared -include preamble struct tag
 * into TU2 when TU2 completes the referenced C23 fixed-type enum with a larger
 * alignment.
 */
enum late_e : unsigned char { LATE_A = 1 } __attribute__((aligned(16)));

_Static_assert(_Alignof(struct box) == 16, "tu2 box align");
_Static_assert(sizeof(struct box) == 32, "tu2 box size");
_Static_assert(__builtin_offsetof(struct box, e) == 16, "tu2 box offset");

_Static_assert(_Alignof(struct box_copy) == 16, "tu2 box_copy align");
_Static_assert(sizeof(struct box_copy) == 32, "tu2 box_copy size");

/*
 * check-name: reexam-init-freeze-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./reexam-init-freeze-tu.inc ./reexam-init-freeze-tu-tu1.inc $file
 */
