/*
 * Preamble extern objects with TU-dependent typeof types must restore their
 * original SYM_NODE attributes across translation units rather than keeping
 * stale layout or alignment metadata from an earlier TU.
 */
struct fwd14 {
	long long x;
	int y;
};
extern typeof(g_ext14) __attribute__((aligned(32))) g_ext14;

int check14_tu2(void)
{
	_Static_assert(sizeof(g_ext14) == sizeof(struct fwd14), "sz");
	_Static_assert(_Alignof(g_ext14) == 32, "align");
	return sizeof(g_ext14);
}

/*
 * check-name: inline-preamble-extern-typeof-attrs
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-extern-typeof-attrs.inc ./inline-preamble-extern-typeof-attrs-tu1.inc $file
 */
