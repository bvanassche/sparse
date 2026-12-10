static inline void tu_hook(void);

static inline void leaf_ctx(void)
{
	tu_hook();
	__context__(-1);
}

static inline void caller_ctx(void)
{
	void (*volatile p)(void) = &leaf_ctx;

	p();
}

static inline void rec_ctx(int n)
{
	if (n > 0) {
		rec_ctx(n - 1);
	} else {
		tu_hook();
		__context__(-1);
	}
}
