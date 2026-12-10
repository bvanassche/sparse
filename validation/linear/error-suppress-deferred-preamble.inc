static int tu_hook(void);

static inline int pre_fn(void)
{
	return tu_hook();
}

static int (*pre_fp)(void) = pre_fn;
