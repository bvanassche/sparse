_Static_assert(sizeof(h_attr_sig()) == sizeof(int), "before");
struct fwd_attr __attribute__((designated_init));

void after_attr(void)
{
	int (*p2)(void) = h_attr_sig;

	(void)p2;
}

/*
 * check-name: inline-preamble-sig-typeof-intra-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./inline-preamble-sig-typeof-intra-tu.inc $file
 *
 * check-error-start
inline-preamble-sig-typeof-intra-tu.c:6:27: warning: incorrect type in initializer (different base types)
inline-preamble-sig-typeof-intra-tu.c:6:27:    expected int ( *p2 )( ... )
inline-preamble-sig-typeof-intra-tu.c:6:27:    got restricted be32 ( * )( ... )
 * check-error-end
 */
