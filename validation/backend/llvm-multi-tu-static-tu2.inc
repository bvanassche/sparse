extern int x;
extern int y;
extern int a[];

int get_x2(void)
{
	return x;
}

int get_y2(void)
{
	return y;
}

int get_a2(void)
{
	return a[0];
}

extern int fn_iso(void);

int (*fn_ptr2)(void) = fn_iso;
