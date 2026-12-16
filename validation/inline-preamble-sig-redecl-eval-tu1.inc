be32 (*tu1_p(void))(void)
{
	return &h_late;
}

int u1_rec(void)
{
	return h_rec(1) + outer_ext();
}

extern short c99_fn(void);
