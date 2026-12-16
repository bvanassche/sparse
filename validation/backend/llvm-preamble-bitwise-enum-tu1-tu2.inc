enum E;
extern enum E ext_e;
extern enum E ext_fn(enum E);
void *pre_e(void)
{
	return &ext_e;
}
void *pre_fn(void)
{
	return (void *)ext_fn;
}
