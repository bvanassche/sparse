int tu0_fn(fn_cb_t *p)
{
	return p(1U);
}

void tu0_blk(unsigned int *p)
{
	call_blk(p);
}

void tu0_vis(fp_vis_alias_t f, unsigned int *x)
{
	f(x);
}
