static int tu_hook(void);
static int pre_fn(void)
{
	return tu_hook() + 1;
}
static int pre_indirect(void)
{
	return tu_hook() + 2;
}
static int pre_by_ext(void)
{
	return 3;
}
int pre_ext(void)
{
	return pre_by_ext();
}
static int pre_by_obj(void)
{
	return 4;
}
static int (*pre_obj_fp)(void) = pre_by_obj;
