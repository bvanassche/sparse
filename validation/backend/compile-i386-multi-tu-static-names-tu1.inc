static int sn_obj;
static int sn_arr[2] = { 1, 2 };
static int sn_fn(void)
{
	return sn_obj + sn_arr[1];
}
int sn_get1(void)
{
	return sn_fn();
}
