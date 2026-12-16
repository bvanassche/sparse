struct BadBf {
	int b : 65;
};

struct Outer {
	struct BadBf *p;
};

static int probe_bf(int x)
{
	struct Outer *o = (void *)0;
	char buf[8];

	return (int)__builtin_object_size((o->p->b && x) ? buf : buf + 1, 0);
}

static struct BadBf live_bf;

static void probe_local(int x)
{
	struct LocalBad {
		int b : 65;
	};
	struct B {
		struct LocalBad *pc;
	};
	(void)sizeof(struct B);
	struct B b = { 0 };
	char buf[8];

	(void)__builtin_object_size((b.pc->b && x) ? buf : buf + 1, 0);
	(void)sizeof(struct LocalBad);
}

/*
 * check-name: bitwise-probe-nested-ptr-tag-error
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-probe-nested-ptr-tag-error.c:2:15: error: bitfield 'b' is wider (65) than its type (int)
bitwise-probe-nested-ptr-tag-error.c:22:23: error: bitfield 'b' is wider (65) than its type (int)
 * check-error-end
 */
