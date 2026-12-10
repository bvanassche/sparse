static int tu_hook(int x);
static int tu_hook2(int x);

static int (*const pre_fp)(int) = tu_hook;
static int (*const pre_arr[1])(int) = { tu_hook2 };
static int pre_call(int x)
{
	return pre_fp(x) + 1;
}
