#define OV __attribute__((overloadable))

#define DEF_OV1(n)							\
	struct ov_s_##n { int x; };					\
	static inline int scale_ov(struct ov_s_##n *p) OV		\
	{								\
		return p->x + (n);					\
	}

#define DEF_OV8(p)							\
	DEF_OV1(p##0) DEF_OV1(p##1) DEF_OV1(p##2) DEF_OV1(p##3)		\
	DEF_OV1(p##4) DEF_OV1(p##5) DEF_OV1(p##6) DEF_OV1(p##7)

DEF_OV8(1)
DEF_OV8(2)
DEF_OV8(3)
DEF_OV8(4)
DEF_OV8(5)
DEF_OV8(6)
DEF_OV8(7)
DEF_OV8(8)

/* Redeclaration chains must still deduplicate cleanly across calls. */
extern int scale_ov(struct ov_s_10 *p) OV;
extern int scale_ov(struct ov_s_87 *p) OV;

/*
 * Parse-time ICE inside a function's own body runs before check_declaration()
 * links the definition onto same_symbol (decl_checked == 0); Pass 2 must still
 * deduplicate it against its forward declaration instead of diagnosing ambiguity.
 */
static int self_ov(int x) OV;
static int self_ov(int x) OV;
static double self_ov(double x) OV;

static int self_ov(int x) OV
{
	_Static_assert(sizeof(self_ov(0)) == sizeof(int), "int overload");
	_Static_assert(sizeof(self_ov(0.0)) == sizeof(double), "double overload");
	return x;
}

static double self_ov(double x) OV
{
	return x;
}

int test_scale(struct ov_s_10 *a, struct ov_s_44 *b, struct ov_s_87 *c)
{
	return scale_ov(a) + scale_ov(b) + scale_ov(c) +
	       self_ov(1) + (int)self_ov(1.0);
}

/*
 * check-name: overloadable candidate deduplication and scaling
 * check-command: sparse -std=c11 -Wno-decl $file
 */
