extern inline __attribute__((gnu_inline)) int gi_pre_single(void)
{
	return 1;
}

extern inline __attribute__((gnu_inline)) int gi_pre_tu2_promo(void)
{
	return 2;
}

extern inline __attribute__((gnu_inline)) int gi_pre_unpromoted(void)
{
	return 3;
}

static void gi_pre_block_decl(void)
{
	extern int gi_pre_blk_ext(void);
	(void)gi_pre_blk_ext;
}

extern inline __attribute__((gnu_inline)) int gi_pre_blk_ext(void)
{
	return 4;
}

int gi_pre_declared(void);
extern inline __attribute__((gnu_inline)) int gi_pre_declared(void)
{
	return 5;
}
