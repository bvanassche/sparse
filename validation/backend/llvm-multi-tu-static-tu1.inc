static int x = 10;
static const int y = 20;
static int a[2] = { 30, 40 };

int get_x1(void)
{
	return x;
}

int get_y1(void)
{
	return y;
}

int get_a1(void)
{
	return a[0];
}

static int fn_iso(void)
{
	return 1;
}

int (*fn_ptr1)(void) = fn_iso;

static int xkind_fn = 42;
static int xkind_var(void)
{
	return 5;
}
int use_xkind1(void)
{
	return xkind_fn + xkind_var();
}
