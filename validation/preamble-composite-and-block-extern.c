/*
 * Preamble TU-dependent composite-prototype typedefs (fn_cb_t), block-scope
 * extern redeclarations inside preamble static inline functions (fn_blk /
 * fp_blk), and typeof() aliases over visible_same function-pointer chains
 * (fp_vis_alias_t) must stay isolated and refresh cleanly in TU1+.
 */
struct sf_cb {
	int x;
} __attribute__((address_space(1)));

int tu1_fn_ok(fn_cb_t *p)
{
	return p(1ULL);
}

int tu1_fn_bad(fn_cb_t *p)
{
	int (*q)(char *) = p;

	(void)q;
	return p();
}

void tu1_blk(unsigned long long *p)
{
	call_blk(p);
}

void tu1_vis(fp_vis_alias_t f, unsigned long long *x)
{
	f(x);
}

/*
 * check-name: preamble-composite-and-block-extern
 * check-command: sparse -m64 -std=gnu11 -Wno-decl -include ./preamble-composite-and-block-extern.inc ./preamble-composite-and-block-extern-tu0.inc $file
 *
 * check-error-start
preamble-composite-and-block-extern.c:18:28: warning: incorrect type in initializer (incompatible argument 1 (different base types))
preamble-composite-and-block-extern.c:18:28:    expected int ( *q )( ... )
preamble-composite-and-block-extern.c:18:28:    got int ( [signed] [usertype] *[signed] p )( ... )
preamble-composite-and-block-extern.c:21:17: error: not enough arguments for function p
 * check-error-end
 */
