int call_from_tu1(int x)
{
	return pre_rec(x);
}

int (*get_pre_addr(void))(int)
{
	return pre_addr;
}

int (*get_pre_late_addr(void))(int)
{
	return get_pre_late_addr_helper();
}
