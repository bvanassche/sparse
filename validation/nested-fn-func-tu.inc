static inline int pre_outer_one(void)
{
	int x = ({
		int in(void)
		{
			return 1;
		}
		in();
	});
	_Static_assert(sizeof(__func__) == 14, "pre_outer_one");
	return x;
}
