/*
 * Preamble TU isolation for inline typeof() function prototypes and shadowed
 * enumerators:
 * - preamble_decl_is_fn() must recognize inline expression/nested typeof()
 *   function prototypes so TU1's enum __bitwise E does not leak into TU2.
 * - find_tu0_preamble_obj_def() must skip enumerator symbols so a preamble
 *   enum { x = 1 } does not cause block-scope extern x to leak TU1's size
 *   into TU2.
 */
int sz_tu2(void)
{
	return (int)(sizeof(f_inl_expr()) * 1000 +
		     sizeof(f_ext_expr()) * 100 +
		     sizeof(f_inl_nest()) * 10 +
		     sizeof(f_ext_nest()));
}

int check_x_tu2(void)
{
	return get_x_size();
}

/*
 * check-name: preamble-inline-typeof-fn-and-enum-shadow
 * check-command: test-linearize -m64 -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-inline-typeof-fn-and-enum-shadow.inc ./preamble-inline-typeof-fn-and-enum-shadow-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$0x22b8$
 * check-output-contains: ret\\.32 *\\$0x8ae$
 * check-output-contains: ret\\.32 *\\$16$
 * check-output-contains: ret\\.32 *\\$1$
 */
