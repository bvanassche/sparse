/*
 * Verify C23 static compound literals inside inline functions share a single
 * static-storage object across inline call sites and out-of-line references,
 * while automatic compound literals remain distinct per call site.
 */

static inline int *get_static(void)
{
	return &(static int){ 10 };
}

static inline int *get_static_local_tag(void)
{
	struct local_box { int v; };
	return &(static struct local_box){ 20 }.v;
}

static inline int *get_auto(void)
{
	return &(int){ 30 };
}

int same_static_ptr(void)
{
	int *p = get_static();
	int *q = get_static();
	return p == q;
}

int same_static_local_tag(void)
{
	int *p = get_static_local_tag();
	int *q = get_static_local_tag();
	return p == q;
}

int distinct_auto_ptr(void)
{
	int *p = get_auto();
	int *q = get_auto();
	return p == q;
}

int *(*take_addr)(void) = get_static;

/*
 * check-name: inline-static-compound-literal
 * check-command: test-linearize -Wno-decl -std=c23 $file
 *
 * check-output-ignore
 * check-output-pattern(2): ret\\.32[[:space:]]*\\$1
 * check-output-pattern(1): seteq\\.32
 */
