static int tu_static(int x)
{
	return x + 30;
}

int c3(int x)
{
	return pre_prom_rec(x) + pre_gnu_rec(x) + pre_tu_callee(x);
}
