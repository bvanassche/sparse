/*
 * Conservative-then-full expansion of an initializer (init_expanded: 1 -> 2)
 * must not re-sort or re-verify already-flattened nested initializers, while
 * still preserving single overlap diagnostics and non-conservative leaf
 * warnings.
 */
struct inner_s {
	short a;
	short b;
	int c;
};

union u_ov {
	struct inner_s s;
	int x;
};

struct outer_s {
	struct inner_s s;
	int z;
};

struct inner_i {
	int a;
	int b;
};

struct outer_i {
	int x;
	struct inner_i in;
	int y;
};

void use_u(const union u_ov *p);
void use_s(const struct outer_s *p);

static int g_cond;

void union_two_expansions(void)
{
	constexpr union u_ov v = { .s = { .b = 1 }, .x = 0 };
	void *p = (void *)v.x;

	(void)p;
	use_u(&v);
}

void union_gnu89_two_expansions(void)
{
	const union u_ov lv = { .s = { .b = 1 }, .x = 0 };
	void *q = (void *)(&g_cond ? 0 : lv.x);

	(void)q;
	use_u(&lv);
}

void struct_two_expansions(void)
{
	constexpr struct outer_s v = { .s = { .b = 1 }, .s = { .a = 2, .b = 3 } };
	void *p = (void *)v.s.a;

	(void)p;
	use_s(&v);
}

void empty_nested_override_once(void)
{
	constexpr struct outer_i o = { .x = 0, .in = {}, .in.b = 3, .y = 4 };
	void *p = (void *)o.x;

	(void)p;
}

void nonempty_nested_override_once(void)
{
	constexpr struct outer_i o = { .x = 0, .in = { .a = 1, .b = 2 }, .in.b = 3, .y = 4 };
	void *p = (void *)o.x;

	(void)p;
}

void leaf_div0_still_warns(void)
{
	const struct outer_i o = { .x = 0, .y = 1 / 0 };
	void *p = (void *)(&g_cond ? 0 : o.x);

	(void)p;
}

/*
 * check-name: expand-init-override-order
 * check-command: test-linearize -std=gnu23 -Woverride-init -Wno-decl $file
 *
 * check-output-start
union_two_expansions:
.L0:
	<entry-point>
	store.64    $0 -> 0[v]
	store.16    $1 -> 2[v]
	store.32    $0 -> 0[v]
	call        use_u, v
	ret


union_gnu89_two_expansions:
.L2:
	<entry-point>
	store.64    $0 -> 0[lv]
	store.16    $1 -> 2[lv]
	store.32    $0 -> 0[lv]
	call        use_u, lv
	ret


struct_two_expansions:
.L4:
	<entry-point>
	store.96    $0 -> 0[v]
	store.16    $1 -> 2[v]
	store.64    $0 -> 0[v]
	store.16    $2 -> 0[v]
	store.16    $3 -> 2[v]
	call        use_s, v
	ret


empty_nested_override_once:
.L6:
	<entry-point>
	ret


nonempty_nested_override_once:
.L8:
	<entry-point>
	ret


leaf_div0_still_warns:
.L10:
	<entry-point>
	ret


 * check-output-end
 *
 * check-error-start
expand-init-override-order.c:59:41: warning: Initializer entry defined twice
expand-init-override-order.c:59:58:   also defined here
expand-init-override-order.c:68:49: warning: Initializer entry defined twice
expand-init-override-order.c:68:59:   also defined here
expand-init-override-order.c:76:49: warning: Initializer entry defined twice
expand-init-override-order.c:76:75:   also defined here
expand-init-override-order.c:84:51: warning: division by zero
 * check-error-end
 */
