int x_init = 1;
static int x_init = 2;

int fn_def(int x)
{
	return x;
}
static int fn_def(int x)
{
	return x + 1;
}

int x_type;
static double x_type;

int fn_type(int x);
static double fn_type(int x);
