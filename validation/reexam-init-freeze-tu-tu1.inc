int tu1_init(void)
{
	struct box b = { .pad = 1, .e = 4, .c1 = 2, .c2 = 3, .x = 99 };
	struct box_copy c = g_ext_copy;

	return b.e + c.e;
}
