static int ps_hook(void)
{
	return 1;
}
int ps_get1(void)
{
	return ps_fn();
}
int (*ps_ptr1)(void) = ps_inl;
int (*ps_rptr1)(void) = ps_reinl;
