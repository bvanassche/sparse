struct fwd17;

static inline int fn17(void)
{
	typedef typeof(((struct fwd17 *)0)->x) local_t;
	extern typeof(((struct fwd17 *)0)->x) local_ext17;
	local_t v = local_ext17;

	return sizeof(v);
}
