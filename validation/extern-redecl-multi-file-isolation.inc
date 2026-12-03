inline int other_tu_inline(int x)
{
	int *p = 0;

	return x + (p == 0);
}

extern typeof(undef_in_other_tu) ctx_dep_var;

int other_tu_blk(void)
{
	extern typeof(({ 1; })) blk_ctx_dep;

	return blk_ctx_dep;
}
