/*
 * TU1 aligned(16) and noderef attributes on an undefined preamble fixed-type
 * enum must not leak into TU2 via preamble externs, typeof(_Alignof(enum E)),
 * or static inline functions returning _Alignof(enum E).
 */
_Static_assert(_Alignof(g) == 1, "g alignment must not leak into TU2");
_Static_assert(sizeof(ga) == 1, "ga size must not leak into TU2");

int f2(void)
{
	enum E *p = &g;
	return hdr_align() + (p == (void *)0);
}

int f2_align_only(void)
{
	return hdr_align();
}

/*
 * check-name: preamble-enum-fixed-attr-tu
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./preamble-enum-fixed-attr-tu.inc ./preamble-enum-fixed-attr-tu-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$1$
 * check-output-contains: ret\\.32 *\\$48$
 */
