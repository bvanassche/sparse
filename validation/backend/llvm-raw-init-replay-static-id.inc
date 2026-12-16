struct Inc;
static void helper(struct Inc *p)
{
}

struct Box {
	void (**p)(struct Inc *);
};

static inline int inl_id_check(void)
{
	static void (*loc_fp)(struct Inc *) = helper;
	static struct Box p_inl = { &loc_fp };

	return p_inl.p == &loc_fp;
}
