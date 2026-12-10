static inline int h_ptr_ops(void)
{
	int __attribute__((address_space(1))) *x = (void *)0;

	return *(int *)x;
}

struct S_ptr {
	char a[sizeof(&h_ptr_ops)];
};

struct Wrap_ptr {
	void *vp;
};

static int take_v(void *x)
{
	return x != (void *)0;
}

extern struct S_ptr *p1, *q1;

static inline int used_in_tu2(void)
{
	typeof(typeof(1 ? p1 : q1)) a1 = p1;
	typeof(typeof(p1 ?: q1)) a2 = p1;
	typeof(typeof(p1 == q1)) a3 = 0;
	typeof(typeof(p1 < q1)) a4 = 0;
	typeof(typeof(p1 = q1)) a5 = p1;
	typeof(typeof((void *)p1)) a6 = p1;
	typeof(typeof((struct S_ptr *)0)) a7 = p1;
	typeof(typeof(take_v(p1))) a8 = 0;
	typeof(typeof((struct Wrap_ptr){ .vp = p1 })) a9 = { p1 };

	return (a1 != (void *)0) + (a2 != (void *)0) + a3 + a4 +
	       (a5 != (void *)0) + (a6 != (void *)0) + (a7 != (void *)0) +
	       a8 + (a9.vp != (void *)0);
}
