/*
 * Multi-TU isolation for collapsed preamble SYM_RESTRICT / SYM_FOULED:
 * - Unwrapping a preamble global's SYM_NODE in TU1 must not leave a double
 *   SYM_NODE -> SYM_NODE that breaks operations on g1 in TU1.
 * - TU1 aligned(16), noderef, and address_space(1) on E2 must not leak onto
 *   bw2_t in TU2.
 * - TU1 collapsing of E3's fouled twin must not leak TU1's tag_f into TU2
 *   through extern typeof(C3) g3_fouled.
 */
_Static_assert(_Alignof(bw2_t) == _Alignof(unsigned short),
	       "bw2_t alignment must not leak from TU1");

int f2_tu2(bw2_t *p)
{
	void *vp = p;
	return (*p != 0) + (vp != (void *)0);
}

_Static_assert(_Generic(g3_fouled,
			typeof(~((__force bw3_t)0)): 1,
			default: 0),
	       "g3_fouled must not leak TU1 tag_f into TU2");

int f3_tu2(bw3_t x)
{
	return (x & g3_fouled) != 0;
}

/*
 * check-name: preamble-enum-collapsed-restrict-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Waddress-space -Wno-decl -include ./preamble-enum-collapsed-restrict-tu.inc ./preamble-enum-collapsed-restrict-tu-tu1.inc $file
 */
