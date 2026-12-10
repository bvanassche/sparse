int t1(void)
{
	return (pre_caller_i() == pre_get_i()) +
	       (pre_caller_a() == pre_get_a());
}
