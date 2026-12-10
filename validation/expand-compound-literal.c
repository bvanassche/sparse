/*
 * Compound-literal initializers must be memoized across
 * expand_symbol_expression() and constant_symbol_value() so diagnostics are
 * emitted once and side-effect cost is preserved.
 */
struct inner {
	int a;
	int b;
};

struct outer {
	int x;
	struct inner in;
	int y;
};

static int cl_override_member(void)
{
	return ((struct outer){ .in = { 0 }, .in.b = 3 }).y;
}

static void cl_override_assign(struct outer *p)
{
	*p = (struct outer){ .in = { 0 }, .in.b = 3 };
}

static int cl_override_truth =
	(&(struct outer){ .in = { 0 }, .in.b = 3, .y = 4 }) ? 1 : 2;

static int cl_div0(void)
{
	return ((struct outer){ .x = 1 / 0 }).x;
}

static int cl_nested_div0(void)
{
	return ((struct inner){
		.a = ((struct inner){
			.a = ((struct inner){
				.a = ((struct inner){
					.a = 1 / 0,
				}).a,
			}).a,
		}).a,
	}).a;
}

static inline int inline_id(int x)
{
	return x;
}

static int cl_via_inline(void)
{
	return inline_id(((struct inner){ .a = 1 / 0 }).a);
}

extern int side_effect(void);

static const struct inner *cl_side_effect_cost(int cond, const struct inner *p)
{
	return cond ? &(const struct inner){ side_effect(), 0 } : p;
}

/*
 * check-name: expand-compound-literal
 * check-command: test-linearize -std=c99 -Woverride-init $file
 * check-output-ignore
 * check-output-excludes: select\\.
 *
 * check-error-start
expand-compound-literal.c:19:34: warning: Initializer entry defined twice
expand-compound-literal.c:19:47:   also defined here
expand-compound-literal.c:24:31: warning: Initializer entry defined twice
expand-compound-literal.c:24:44:   also defined here
expand-compound-literal.c:28:28: warning: Initializer entry defined twice
expand-compound-literal.c:28:41:   also defined here
expand-compound-literal.c:32:40: warning: division by zero
expand-compound-literal.c:41:48: warning: division by zero
expand-compound-literal.c:55:50: warning: division by zero
 * check-error-end
 */
