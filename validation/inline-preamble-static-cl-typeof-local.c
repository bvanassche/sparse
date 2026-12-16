/*
 * pin_unreplaced_local_tags() must register preamble static locals before
 * cloning static compound literals so a static compound literal whose type
 * references a static typeof local sees the current TU's cloned local type.
 */
struct sf8 {
	int x;
} __attribute__((address_space(1)));

int (*tu2_fp(void))(void)
{
	return &f_cl_local;
}

int tu2_cl_local(void)
{
	return f_cl_local();
}

/*
 * check-name: inline-preamble-static-cl-typeof-local
 * check-command: test-linearize -std=gnu23 -Wno-decl -include ./inline-preamble-static-cl-typeof-local.inc ./inline-preamble-static-cl-typeof-local-tu1.inc $file
 *
 * check-output-ignore
 * check-output-contains: ret\.32 *\$4
 * check-output-contains: ret\.32 *\$16
 */
