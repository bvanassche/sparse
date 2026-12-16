struct uf {
	union {
		double d;
		long b;
	} u;
	int c;
};

static inline const struct uf *get_uf_cl(void)
{
	return &(static const struct uf){ { .d = 1.5 }, 2 };
}

const void *tu0_uf(void)
{
	return get_uf_cl();
}
