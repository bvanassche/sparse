static inline int require_const(int n)
{
	__builtin_warning(!__builtin_constant_p(n), "n must be constant");
	return n;
}

static inline int wrapper_rc(void)
{
	return require_const(1);
}

static inline int chain_leaf(int x)
{
	return x + 1;
}

static inline int chain_mid(int x)
{
	return chain_leaf(x);
}

static inline int wrapper_chain(void)
{
	return chain_mid(1);
}

inline int ext_h(void);

static inline int wrap_ext(int x)
{
	return x + ext_h();
}
