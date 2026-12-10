int f1(void)
{
	extern int a[];

	a[3] = 1;
	return a[0];
}
