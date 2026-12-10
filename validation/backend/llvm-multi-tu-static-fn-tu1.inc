static int helper_fn(int x)
{
	return x + 1;
}

int call_tu1(void)
{
	return helper_fn(10);
}

static int decl_only_fn(int x);

int call_decl_only(void)
{
	return decl_only_fn(1);
}
