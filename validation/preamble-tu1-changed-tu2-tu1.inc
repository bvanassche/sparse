struct sf {
	int a;
} __attribute__((packed));

_Static_assert(sizeof(bw_t) == 8, "tu1 bw_t");

int f_tu1(void)
{
	return get_bw_size();
}
