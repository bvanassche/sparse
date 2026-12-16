union U {
	int a;
	float b;
};

static union U arr[];

static inline union U *get_arr(void)
{
	return arr;
}
