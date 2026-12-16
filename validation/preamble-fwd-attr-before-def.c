/*
 * Verify a forward attribute redeclaration before a plain definition of a
 * preamble tag in TU1 promotes the tag's snapshot to suspend_only so the
 * definition and its attributes persist into TU2 instead of being wiped.
 */
_Static_assert(sizeof(struct S) == sizeof(int), "struct S persists");
_Static_assert(sizeof(union U) == sizeof(long *), "union U persists");
_Static_assert(_Alignof(enum E) == 16, "enum E align persists");

/*
 * check-name: preamble-fwd-attr-before-def
 * check-command: sparse -std=gnu23 -Wdesignated-init -Wno-decl -include preamble-fwd-attr-before-def.inc preamble-fwd-attr-before-def-tu1.inc $file
 */
