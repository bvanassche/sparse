static int get_only(void)
{
	return ((int[]){ 5, 6 })[1];
}

static int get_both(int i)
{
	return ((int[]){ 5, 6 })[1] + ((int[]){ 100, 200 })[i];
}
