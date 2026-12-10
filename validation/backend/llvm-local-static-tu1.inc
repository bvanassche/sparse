union u_fb {
	int a;
	double d;
};

static union u_fb fb_u = { .a = 1 };

void *get_fb_u1(void)
{
	return &fb_u;
}

int get_loc_coll1(void)
{
	static int loc_coll;
	return loc_coll;
}

int get_auto_coll1(void)
{
	int auto_coll = 10;
	volatile int *p = &auto_coll;
	return *p;
}
