int f1(void)
{
	p[0] = 999;
	pp[0][0] = 888;
	return p[0] + pp[0][0] + ++(*get_cl()) + ++(*get_cl_inline()) +
	       ++(*get_cl_ptr());
}
