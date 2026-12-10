struct N {
	struct N *other;
	int v;
};
static struct N a;
static struct N b = { &a, 20 };
static struct N a = { &b, 10 };
static int s = 10;
static int t;
static int *p = &t;
static int t = 30;
