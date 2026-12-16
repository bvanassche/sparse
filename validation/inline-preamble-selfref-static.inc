struct Tag;
struct SelfNode {
	struct SelfNode *a;
	struct SelfNode *b;
	typeof((struct Tag *)0) p;
};

static inline struct SelfNode *selfref_static_dag(void)
{
	static struct SelfNode c0 = { &c0, &c0, (void *)0 };
	static struct SelfNode c1 = { &c0, &c0, (void *)0 };
	static struct SelfNode c2 = { &c1, &c1, (void *)0 };
	static struct SelfNode c3 = { &c2, &c2, (void *)0 };
	static struct SelfNode c4 = { &c3, &c3, (void *)0 };
	static struct SelfNode c5 = { &c4, &c4, (void *)0 };
	static struct SelfNode c6 = { &c5, &c5, (void *)0 };
	static struct SelfNode c7 = { &c6, &c6, (void *)0 };
	static struct SelfNode c8 = { &c7, &c7, (void *)0 };
	static struct SelfNode c9 = { &c8, &c8, (void *)0 };
	static struct SelfNode c10 = { &c9, &c9, (void *)0 };
	static struct SelfNode c11 = { &c10, &c10, (void *)0 };
	static struct SelfNode c12 = { &c11, &c11, (void *)0 };
	static struct SelfNode c13 = { &c12, &c12, (void *)0 };
	static struct SelfNode c14 = { &c13, &c13, (void *)0 };
	static struct SelfNode c15 = { &c14, &c14, (void *)0 };
	static struct SelfNode c16 = { &c15, &c15, (void *)0 };
	static struct SelfNode c17 = { &c16, &c16, (void *)0 };
	static struct SelfNode c18 = { &c17, &c17, (void *)0 };
	static struct SelfNode c19 = { &c18, &c18, (void *)0 };
	static struct SelfNode c20 = { &c19, &c19, (void *)0 };

	return &c20;
}
