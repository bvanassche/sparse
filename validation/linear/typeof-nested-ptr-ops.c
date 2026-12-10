/*
 * Nested typeof(typeof(...)) over pointer-target-examining expressions
 * inside an unused static inline function must not eagerly examine struct
 * pointees or emit unused static inline helpers.
 */

static inline int unused_h(void)
{
	return 42;
}

struct S {
	char a[sizeof(&unused_h)];
};

struct Wrap {
	void *vp;
};

static int take_v(void *x)
{
	return x != (void *)0;
}

extern struct S *p, *q;

static inline void unused_fn(void)
{
	typeof(typeof(1 ? p : q)) a1;
	typeof(typeof(p ?: q)) a2;
	typeof(typeof(p == q)) a3;
	typeof(typeof(p < q)) a4;
	typeof(typeof(p = q)) a5;
	typeof(typeof((void *)p)) a6;
	typeof(typeof((struct S *)0)) a7;
	typeof(typeof(take_v(p))) a8;
	typeof(typeof((struct Wrap){ .vp = p })) a9;

	(void)a1;
	(void)a2;
	(void)a3;
	(void)a4;
	(void)a5;
	(void)a6;
	(void)a7;
	(void)a8;
	(void)a9;
}

int main(void)
{
	return 0;
}

/*
 * check-name: linear-typeof-nested-ptr-ops
 * check-command: test-linearize -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^main:$
 * check-output-excludes: ^unused_h:$
 */
