static int s = 1;

int tu1_a(void)
{
	return pre_get() == get_leaf();
}

int tu1_b(void)
{
	return pre_p == get_leaf();
}

int tu1_s(void)
{
	return pre_get_s() == leaf_s;
}
