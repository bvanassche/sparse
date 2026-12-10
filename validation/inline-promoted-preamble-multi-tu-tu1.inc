static int tu_static(int x)
{
	return x + 10;
}

int c1(int x)
{
	return pre_prom_rec(x) + pre_gnu_rec(x) + pre_tu_callee(x);
}
