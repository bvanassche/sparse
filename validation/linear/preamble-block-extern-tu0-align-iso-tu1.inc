enum __attribute__((aligned(16))) G : unsigned char;

int tu1_plain(void)
{
	return blk_plain_short(0);
}

int tu1_dep_plain(void)
{
	return blk_dep_plain_short(0);
}
