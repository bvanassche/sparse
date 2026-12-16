_Static_assert(sizeof(bw_t) == 8, "tu2 bw_t");

int f_tu2(void)
{
	bw_t a = 0;

	tu0_var = a;
	return get_bw_size();
}

/*
 * check-name: preamble-tu1-changed-tu2
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-tu1-changed-tu2.inc ./preamble-tu1-changed-tu2-tu1.inc $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\.32 *\$8$
 *
 * check-error-start
preamble-tu1-changed-tu2.c:7:17: warning: incorrect type in assignment (different base types)
preamble-tu1-changed-tu2.c:7:17:    expected restricted bw_t [addressable] [toplevel] [usertype] tu0_var
preamble-tu1-changed-tu2.c:7:17:    got restricted bw_t [usertype] a
 * check-error-end
 */
