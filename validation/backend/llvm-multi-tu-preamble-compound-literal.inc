static int *p = (int[]){ 10, 20 };
static int **pp = (int *[]){ (int[]){ 30, 40 } };

static int *get_cl(void)
{
	return &(static int){ 20 };
}

static inline int *get_cl_inline(void)
{
	return &(static int){ 25 };
}

static int *get_cl_ptr(void)
{
	static int *q = &(static int){ 35 };

	return q;
}
