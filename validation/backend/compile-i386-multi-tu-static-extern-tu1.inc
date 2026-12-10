static int se_def = 1;
static int se_ext = 10;
static int se_fn(void)
{
	return se_def + se_ext;
}
int se_get1(void)
{
	return se_fn();
}
