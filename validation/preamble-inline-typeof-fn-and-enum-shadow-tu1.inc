enum __attribute__((bitwise)) E : unsigned char;
enum __attribute__((aligned(16))) E2 : unsigned char;

int sz_tu1(void)
{
	return (int)(sizeof(f_inl_expr()) * 1000 +
		     sizeof(f_ext_expr()) * 100 +
		     sizeof(f_inl_nest()) * 10 +
		     sizeof(f_ext_nest()));
}

int check_x_tu1(void)
{
	return get_x_size();
}
