/* TU 2: normal non-overloadable declarations must not collide with TU 1 */
int mt_fn(int x)
{
	return x;
}

int mt_def_ov(int x)
{
	return x;
}

extern int pos_mt(const void *p);

int call_pos_mt(const void *p)
{
	return (&pos_mt)(p);
}
