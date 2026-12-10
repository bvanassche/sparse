int t1(void)
{
	return (pre_caller() == pre_get_static()) + *tu_get_static();
}
