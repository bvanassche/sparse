static int inline_callee(int x);
static int pre_fn(int x)
{
	return inline_callee(x);
}
int (*const pre_fp)(int) = inline_callee;
int pre_pub_fn(int x)
{
	return inline_callee(x);
}
