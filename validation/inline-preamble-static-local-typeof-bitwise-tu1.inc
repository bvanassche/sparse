int tu1_f(void)
{
	(void)named_static_local_addr();
	return two_step_bw_with_static_raw(8) + two_step_bw_with_static_raw(8);
}
