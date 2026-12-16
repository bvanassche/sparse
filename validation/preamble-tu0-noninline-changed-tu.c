struct sf {
	int x;
} __attribute__((packed));

void tu1_changed(void)
{
	bw_t a = 0;
	bw_t b = id_bw(a);
	(void)b;
}

/*
 * check-name: preamble-tu0-noninline-changed-tu
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl -include ./preamble-tu0-noninline-global-refresh.inc $file
 *
 * check-error-start
preamble-tu0-noninline-changed-tu.c:8:24: warning: incorrect type in argument 1 (different base types)
preamble-tu0-noninline-changed-tu.c:8:24:    expected restricted bw_t [usertype] x
preamble-tu0-noninline-changed-tu.c:8:24:    got restricted bw_t [usertype] a
preamble-tu0-noninline-changed-tu.c:8:23: warning: incorrect type in initializer (different base types)
preamble-tu0-noninline-changed-tu.c:8:23:    expected restricted bw_t [usertype] b
preamble-tu0-noninline-changed-tu.c:8:23:    got restricted bw_t
 * check-error-end
 */
