static inline int h_unused(void)
{
	int *p = 1;
	(void)p;
	return 0;
}

static inline int h_used(void)
{
	return 42;
}

typedef typeof((void)&h_unused, 0) T_unused_redecl;
typedef T_unused_redecl T_unused_redecl;

typedef typeof((void)&h_unused, 0) T_unused_ext;

typedef typeof((void)&h_used, 0) T_used;
typedef T_used T_used;

struct defer_B {
	typeof(&h_unused) fp;
};

struct defer_A {
	struct defer_B *b;
};

struct defer_C {
	struct defer_A *a1;
	struct defer_A a2;
};

extern struct defer_C g_defer_c;

static inline void unused_budget_revisit(void)
{
	typeof(typeof(g_defer_c.a2.b->fp)) x;
	(void)x;
}
