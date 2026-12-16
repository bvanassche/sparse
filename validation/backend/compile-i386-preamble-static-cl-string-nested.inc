struct Inner {
	const char *s;
};

struct Outer {
	const struct Inner *in;
	const char *s;
};

static inline const struct Outer *get_outer(void)
{
	return &(static const struct Outer){
		.in = &(static const struct Inner){ "nested" },
		.s = "hello",
	};
}

const struct Outer *tu0_fn(void)
{
	return get_outer();
}
