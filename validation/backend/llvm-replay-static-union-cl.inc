union U {
	int a;
	long b;
};

struct UBox {
	const union U *p;
};

static inline const union U *pre_get_u(void)
{
	auto r = (struct UBox){ .p = &(static const union U){ 0 } };
	return r.p;
}

const union U *(*pre_fp)(void) = pre_get_u;
