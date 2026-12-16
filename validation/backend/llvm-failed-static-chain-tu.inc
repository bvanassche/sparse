extern int ext;
union U {
	int a;
	long b;
};

static union U arr[];
static union U arr[2] = { { .a = (int)(long)&ext } };
static union U *p_pre = arr;

static inline union U *get_arr(void)
{
	return arr;
}
