int (*u_fa1(void))(void)
{
	return fa;
}

extern inline int fa(void)
{
	return 1;
}

int fb(void)
{
	return 10;
}

int (*(*u_fb1(void))(void))(void)
{
	return get_fb;
}

int fc(void)
{
	return 20;
}

int (*u_fc1(void))(void)
{
	return get_fc();
}

int (*u_sh1(void))(int)
{
	return g_shift;
}

int fd(void)
{
	return 30;
}

void blk_tu1(void)
{
	extern int (*fp_blk)(void);
	(void)fp_blk;
}
