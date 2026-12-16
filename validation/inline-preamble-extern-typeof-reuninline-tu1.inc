struct sf6a {
	be32 x;
};

int tu1_use(int v)
{
	int (*fp)(be32) = promo6;

	return (fp != (void *)0) + once6(v);
}
