int tu1_live_cl(void)
{
	return *pre_live_static_cl() + *pre_live_static_cl_nested() +
	       (pre_live_auto_vs_static() == pre_live_static_cl());
}
