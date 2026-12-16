struct other {
	int y;
};
struct other oth;

int tu1_ok(void)
{
	bw_t a = 0;
	bw_t b = id_bw(a);
	bw_t c = fwd_bw(a);
	bw_t d = g_bw ^ g_tent ^ g_stat ^ wrap_helper_bw(a);

	return (b == c) + (d == a);
}

void tu1_bad(void)
{
	id_bw(1);
	g_bw = 1;
}

/*
 * check-name: preamble-tu0-noninline-global-refresh
 * check-command: test-linearize -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-tu0-noninline-global-refresh.inc $file
 *
 * check-output-ignore
 * check-output-contains: ^helper_bw:
 * check-error-start
preamble-tu0-noninline-global-refresh.c:18:15: warning: incorrect type in argument 1 (different base types)
preamble-tu0-noninline-global-refresh.c:18:15:    expected restricted bw_t [usertype] x
preamble-tu0-noninline-global-refresh.c:18:15:    got int
preamble-tu0-noninline-global-refresh.c:19:14: warning: incorrect type in assignment (different base types)
preamble-tu0-noninline-global-refresh.c:19:14:    expected restricted bw_t [addressable] [toplevel] [usertype] g_bw
preamble-tu0-noninline-global-refresh.c:19:14:    got int
 * check-error-end
 */
