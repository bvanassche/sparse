typedef unsigned int __attribute__((bitwise)) be32_t;

union U {
	int a;
	long b;
};

struct UBox {
	const union U *p;
};

static inline const union U *get_static_u_warn(void)
{
	auto r = (struct UBox){ .p = &(static const union U){ .a = (be32_t)1 } };
	enum { E = sizeof(r) };
	return r.p + (E - E);
}

const union U *use_u(void)
{
	return get_static_u_warn();
}

/*
 * check-name: replay-static-union-cl-warn
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
replay-static-union-cl-warn.c:14:69: warning: cast to restricted be32_t
replay-static-union-cl-warn.c:14:69: warning: incorrect type in initializer (different base types)
replay-static-union-cl-warn.c:14:69:    expected int a
replay-static-union-cl-warn.c:14:69:    got restricted be32_t [usertype]
 * check-error-end
 */
