/*
 * TU0-defined bitwise typedef objects over an undefined fixed-type preamble
 * enum must snapshot the underlying enum in TU0 so TU1 aligned() attributes
 * do not mutate the TU0 object's alignment, while preserving bitwise type
 * compatibility with TU1 uses of the same typedef.
 */
enum __attribute__((aligned(16))) E : unsigned short;

_Static_assert(_Alignof(enum E) == 16, "TU1 enum E align must be 16");
_Static_assert(_Alignof(bw_e) == 16, "TU1 bw_e align must be 16");
_Static_assert(_Alignof(g_bw) == 2, "TU0-defined g_bw align must stay 2");

int use_ok(bw_e x)
{
	bw_e *p = &g_bw;

	g_bw = x;
	take_bw(x);
	take_bw(g_bw);
	return (*p == x) + ((g_bw | x) != 0) + ((~g_bw & x) != 0);
}

void use_bad(bw_other o)
{
	g_bw = 1;
	g_bw = o;
	take_bw(1);
}

/*
 * check-name: preamble-tu0-restrict-enum-align
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include preamble-tu0-restrict-enum-align.inc preamble-tu0-restrict-enum-align-tu0.inc $file
 *
 * check-error-start
preamble-tu0-restrict-enum-align.c:25:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-enum-align.c:25:14:    expected restricted E [addressable] [assigned] [toplevel] [usertype] g_bw
preamble-tu0-restrict-enum-align.c:25:14:    got int
preamble-tu0-restrict-enum-align.c:26:14: warning: incorrect type in assignment (different base types)
preamble-tu0-restrict-enum-align.c:26:14:    expected restricted E [addressable] [assigned] [toplevel] [usertype] g_bw
preamble-tu0-restrict-enum-align.c:26:14:    got restricted bw_other [usertype] o
preamble-tu0-restrict-enum-align.c:27:17: warning: incorrect type in argument 1 (different base types)
preamble-tu0-restrict-enum-align.c:27:17:    expected restricted E [usertype] x
preamble-tu0-restrict-enum-align.c:27:17:    got int
 * check-error-end
 */
