static int tu_hook(void)
{
	return 10;
}
int call1(void)
{
	return pre_fn();
}
int (*ind_fp1)(void) = pre_indirect;
int call_obj1(void)
{
	return pre_obj_fp();
}
