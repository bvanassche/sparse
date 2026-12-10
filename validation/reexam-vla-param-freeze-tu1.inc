void (*p1)(int, int *) = f_p1;
void (*p3)(int) = f_p3;
void (*ppa)(int, int *) = f_pa;
void tu1_calls(int n, int *p)
{
	f_pa(n, p);
	f_pd(n);
	use_pm(p);
	use_pm2(p);
}
