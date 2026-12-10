extern inline int pre_ext_inl(void)
{
	return 42;
}

int tu1_call(void)
{
	return pre_ext_inl();
}
