static int tu_hook1(int x);
static int tu_hook2(int x);
static int tu_hook3(int x);
static int tu_hook4(int x);
static int tu_hook5(int x);

static int (*const pre_fp)(int) = tu_hook1;
static int pre_direct(int x)
{
	return tu_hook2(x) + 1;
}

static int (*const pre_fp_inner)(int) = tu_hook3;
static int (*const pre_fp_file)(int) = tu_hook5;
static int pre_fn_inner(int x)
{
	int tu_hook4(int);

	return tu_hook4(x) + 1;
}

static int pre_fn_inner_obj(int x)
{
	extern int (*const pre_fp_inner)(int);

	return pre_fp_inner(x);
}
