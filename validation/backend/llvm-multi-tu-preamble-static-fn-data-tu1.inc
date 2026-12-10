static int helper(int x)
{
	return x + 1;
}
int (*fp1)(void) = get_si;
int f1(int x)
{
	s = 99;
	return get_s() + fp1() + mid(x);
}
