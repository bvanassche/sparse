struct sf {
	int a;
} __attribute__((packed));

_Static_assert(sizeof(bw_t) == 8, "tu1 bw_t");

void tu1(void)
{
	bw_t a = 0;

	g_pub = a;
	g_ctrl = a;
}

/*
 * check-name: preamble-tu0-fwd-fn-and-trailing-extern
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-tu0-fwd-fn-and-trailing-extern.inc $file
 *
 * check-error-start
preamble-tu0-fwd-fn-and-trailing-extern.c:11:15: warning: incorrect type in assignment (different base types)
preamble-tu0-fwd-fn-and-trailing-extern.c:11:15:    expected restricted bw_t extern [addressable] [toplevel] [usertype] g_pub
preamble-tu0-fwd-fn-and-trailing-extern.c:11:15:    got restricted bw_t [usertype] a
preamble-tu0-fwd-fn-and-trailing-extern.c:12:16: warning: incorrect type in assignment (different base types)
preamble-tu0-fwd-fn-and-trailing-extern.c:12:16:    expected restricted bw_t [addressable] [toplevel] [usertype] g_ctrl
preamble-tu0-fwd-fn-and-trailing-extern.c:12:16:    got restricted bw_t [usertype] a
 * check-error-end
 */
