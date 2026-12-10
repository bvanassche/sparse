struct rec_node {
	struct rec_node *p1, *p2, *p3, *p4, *p5, *p6;
	int val;
};

static int rec_typeof_ok(struct rec_node *n)
{
	typeof(struct rec_node *) q = n;
	return q ? q->val : 0;
}

int tu2_use(void)
{
	const int ci = 0;
	typeof_unqual(typeof(const typeof(ci))) x = 1;
	x = 2;
	return (g_used != (void *)0 ? x : 0) + (int)sizeof(g_used_cl);
}

/*
 * check-name: typeof-nested-defer-tu
 * check-command: sparse -std=gnu23 -Wno-decl -include ./typeof-nested-defer-tu.inc ./typeof-nested-defer-tu-tu1.inc $file
 *
 * check-error-start
typeof-nested-defer-tu.c: note: in included file (through builtin):
./typeof-nested-defer-tu.inc:14:18: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-tu.inc:14:18:    expected int *p
./typeof-nested-defer-tu.inc:14:18:    got int
./typeof-nested-defer-tu.inc:42:18: warning: incorrect type in initializer (different base types)
./typeof-nested-defer-tu.inc:42:18:    expected int *p
./typeof-nested-defer-tu.inc:42:18:    got int
 * check-error-end
 */
