static int tu1_take(void)
{
	int (*pattr)(void) = h_has_attr;
	int (*pasig)(void) = h_attr_sig;

	return pattr() + pasig();
}
