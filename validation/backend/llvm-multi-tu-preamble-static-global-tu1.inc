static int s = 111;
int f1(void)
{
	return s + s_init;
}
int (*g1)(void) = &get_s;
