int (*tu1_fp(void))(void)
{
	return &f_cl_local;
}

int tu1_cl_local(void)
{
	return f_cl_local();
}
