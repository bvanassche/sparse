int pre_err(void)
{
	(void)undef_vla;
	fn_proto((int *)0);
	fn_still_vla((int *)0);
	return 0;
}
