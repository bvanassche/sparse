int f1(void)
{
	extern int a;

	return ++a;
}

int g1(void)
{
	return a;
}

int tf1(void)
{
	extern int t;

	return ++t;
}

int tg1(void)
{
	return t;
}
