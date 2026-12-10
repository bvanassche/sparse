/*
 * Duplicating function-scope local struct/union tags in inline.c must also
 * clone anonymous compound-literal / union-cast symbols (updating their
 * ctype.base_type and initializer) and pin local tags of static anonymous
 * compound literals so auto declarations evaluated during parse do not fail
 * with "error: invalid initializer".
 */
static inline int outer_uc(void)
{
	union ls { int x; };
	auto r = (union ls)1;
	_Static_assert(sizeof(r) > 0, "r_uc");
	return r.x;
}

static inline int outer_cl(void)
{
	struct ls { int x; int y; };
	auto r = (struct ls){ .x = 1, .y = 2 };
	_Static_assert(sizeof(r) > 0, "r_cl");
	return r.x + r.y;
}

static inline int outer_param_cl(int a)
{
	struct ls { int x; };
	auto r = (struct ls){ .x = a };
	_Static_assert(sizeof(r) > 0, "r_pcl");
	return r.x;
}

static inline int outer_static_cl(void)
{
	struct ls { int x; };
	auto r = (static struct ls){ .x = 7 };
	_Static_assert(sizeof(r) > 0, "r_scl");
	return r.x;
}

int f_uc(void)
{
	return outer_uc() + outer_uc();
}

int f_cl(void)
{
	return outer_cl();
}

int f_pcl(void)
{
	return outer_param_cl(10) + outer_param_cl(20);
}

int f_scl(void)
{
	return outer_static_cl();
}

/*
 * Each cleanup path gets its own copy of the inlined cleanup function. The
 * compound literal in that copy must be deep-copied so that its initializer
 * refers to the copy of 'q'.
 */
struct cs { int x; };
void consume_cs(struct cs);

static inline void clean_cs(int *p)
{
	int q = *p;

	consume_cs((struct cs){ .x = q });
}

int f_cleanup_cl(int c)
{
	int x __attribute__((cleanup(clean_cs))) = 42;

	if (c)
		return 1;
	return x;
}

/*
 * check-name: inline-copy-local-tag-cl
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$2$
 * check-output-contains: ret\\.32 *\\$30$
 * check-output-excludes: ret\\.32 *\\$0$
 * check-output-pattern(2): call *consume_cs, \\$42$
 * check-output-excludes: call *consume_cs, UNDEF
 */
