struct g_inner {
	unsigned flags : 1;
	int val;
};

struct g_a;
struct g_b;
struct g_c;

struct g_a {
	struct g_b *b;
	struct g_c *c;
	struct g_a *self;
	struct g_inner in;
};

struct g_b {
	struct g_a *a;
	struct g_c *c;
	unsigned flags : 1;
};

struct g_c {
	struct g_a *a;
	struct g_b *b;
	int flex[];
};

static inline int check_graph(struct g_a *p)
{
	_Static_assert(sizeof(*p) > 0, "ok");
	_Static_assert(sizeof(p->b) == sizeof(void *), "ptr");
	if (p->b)
		return p->in.val;
	return 0;
}

int use_graph(struct g_a *p)
{
	return check_graph(p);
}

/*
 * check-name: probe-clone-large-struct-graph
 * check-command: sparse -std=gnu23 -Wno-decl $file
 */
