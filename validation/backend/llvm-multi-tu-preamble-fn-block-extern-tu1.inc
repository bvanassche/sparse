int f1_g(void)
{
	return bump_g();
}

int f1_ig(void)
{
	return ibump_g();
}

int f1_cig(void)
{
	return call_ibump_g();
}

int f1_get_g(void)
{
	return g;
}

int f1_t(void)
{
	return bump_t();
}

int f1_get_t(void)
{
	return t;
}

struct S *f1_pst(void)
{
	return iget_p_st();
}

struct S *f1_st(void)
{
	return &st;
}
