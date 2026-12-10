struct in { int a, b; };
struct mid { struct in i; };
struct arr { int v[4]; };
struct out { int x; struct in s; };
struct S3 { int a, b, c; };

/* A later initializer overrides an earlier one, also if it starts earlier. */
int member_then_nested(int x, int y)
{
	struct mid v = { .i.b = x, .i = { .b = y } };
	return v.i.b;
}

int member_then_nested_full(int x, int y)
{
	struct mid v = { .i.b = x, .i = { .a = 1, .b = y } };
	return v.i.b;
}

int member_then_nested_literal(int x, int y)
{
	return ((struct mid){ .i.b = x, .i = { .b = y } }).i.b;
}

int nested_then_member(int x, int y)
{
	struct mid v = { .i = { .b = x }, .i.b = y };
	return v.i.b;
}

int nested_then_member_first(int x, int y)
{
	struct mid v = { .i = { .b = x, .a = 1 }, .i.a = y };
	return v.i.a;
}

int range_then_element(int x, int y)
{
	struct arr v = { .v = { [0 ... 3] = x, [2] = y } };
	return v.v[2];
}

int struct_range_then_elem0(int d, int o)
{
	struct in v[3] = { [0 ... 2] = { d, d }, [0] = { o, o } };
	return v[0].a;
}

int strided_range_then_elem0(int x, int y)
{
	struct in v[2] = { [0 ... 1].b = x, [0] = { .b = y } };
	return v[0].b;
}

/* Non-overridden entries inside a later strided range must survive. */
int strided_range_keeps_gap(int x, int y)
{
	struct in v[2] = { [1].a = x, [0 ... 1].b = y };
	return v[1].a;
}

int strided_range_const(void)
{
	struct in v[2] = { [1].a = 7, [0 ... 1].b = 5 };
	return v[1].a;
}

int strided_2d_keeps_gap(void)
{
	int v[2][2] = { { [1] = 14 }, [0 ... 1][0] = 15 };
	return v[0][1];
}

int struct_range_const(void)
{
	struct in v[3] = { [0 ... 2] = { 72, 73 }, [0] = { 74, 75 } };
	return v[0].a;
}

/* The value of a member that precedes a nested initializer is known. */
int nested_after_scalar(void)
{
	struct out v = { .x = 0, .s = { .a = 1 } };
	return 1 / v.x;
}

int nested_after_scalar_literal(void)
{
	return 1 / ((struct out){ .x = 0, .s = { 1, 2 } }).x;
}

int positional(void)
{
	struct out v = { 0, { 1, 2 } };
	return 1 / v.x;
}

int strided_gap_div0(void)
{
	struct S3 v[2] = { [1].b = 1 / 0, [0 ... 1].c = 5 };
	return v[1].b;
}

/* Range overriding an earlier element and partial/empty subobject overrides. */
int elem_then_range_const(void)
{
	int a[4] = { [2] = 5, [0 ... 3] = 6 };
	return a[2];
}

int elem_then_range_var(int x)
{
	int a[4] = { [2] = x, [0 ... 3] = 6 };
	return a[2];
}

int strided_range_offset(int y)
{
	struct in v[3] = { [1 ... 2].b = y };
	return v[2].b;
}

int strided_range_zero_elem0(int y)
{
	struct in v[3] = { [1 ... 2].b = y };
	return v[0].b;
}

int partial_override_zeros(int x)
{
	struct mid v = { .i.b = x, .i = { .a = 1 } };
	return v.i.b;
}

int empty_override_zeros(int x)
{
	struct mid v = { .i.b = x, .i = {} };
	return v.i.b;
}

union u_ov { struct in s; long long raw; };
int union_override_zeros(int x)
{
	union u_ov u = { .s = { 10, x }, .s = { .a = 1 } };
	return u.s.b;
}

int struct_range_partial_zeros(int x)
{
	struct in v[4] = { [2].b = x, [0 ... 3] = { .a = 1 } };
	return v[2].b;
}

int side_fn(void);

int range_side_effects(void)
{
	int i = 0;
	int a[4] = { [0 ... 3] = side_fn() };
	int b[4] = { [0 ... 3] = i++ };

	return a[0] + a[3] + b[0] + b[3] + i;
}

int range_label_stmt_expr(int c)
{
	int a[4] = {
		[0 ... 3] = ({
			__label__ out;
			int r = 1;
			if (c)
				goto out;
			r = 2;
		out:
			r;
		})
	};
	return a[0] + a[3];
}

int range_gt64_override(void)
{
	int a[70] = { [2] = 5, [0 ... 64] = 6 };
	return a[2];
}

struct str_s { char s[8]; };

int string_override_zeros(void)
{
	struct str_s a = { .s[4] = 'X', .s = "hi" };
	return a.s[4];
}

int string_then_char_keeps(void)
{
	struct str_s a = { .s = "hi", .s[4] = 'Y' };
	return a.s[4];
}

struct u_pair { int a, b; };
union u_sw { struct u_pair s; int x; };
struct s_wrap_u { int p; union u_sw u; };

int union_switch_unbraced(int v, int w)
{
	union u_sw u = { .x = v, .s.b = w };
	int *p = &u.s.a;
	return *p;
}

int struct_union_switch_unbraced(int v, int w)
{
	struct s_wrap_u s = { .p = 42, .u.x = v, .u.s.b = w };
	return s.p + s.u.s.a;
}

int union_switch_back(int a, int b, int c)
{
	union u_sw u = { .s.a = a, .x = b, .s.b = c };
	return u.s.a;
}

int struct_union_same_member(int v, int w)
{
	struct s_wrap_u s = { .u.s.a = v, .u.s.b = w };
	return s.u.s.a;
}

int union_range_switch(int v, int w)
{
	union u_sw a[4] = { [2].x = v, [0 ... 3].s.b = w };
	return a[2].s.a;
}

struct u_big_pad { int pad, tail; };
union u_char_big { char c; struct u_big_pad big; };
struct w_char_big { union u_char_big u; };

int union_ordered_range_switch(void)
{
	struct w_char_big a[2] = { [0].u.c = 1, [0 ... 1].u.big.tail = 2 };
	return a[0].u.big.pad;
}

int union_range_then_single(void)
{
	union u_sw a[4] = { [0 ... 3].x = 137, [2].s.b = 2 };
	return a[2].s.a;
}

int union_range_then_range(void)
{
	union u_sw a[4] = { [0 ... 3].x = 138, [0 ... 3].s.b = 2 };
	return a[2].s.a;
}

int union_range_keeps_active(void)
{
	union u_sw a[4] = { [1].s.a = 99, [2].x = 139, [0 ... 3].s.b = 2 };
	return a[1].s.a;
}

int union_range_single_range_keep(void)
{
	union u_sw a[4] = { [0 ... 3].x = 140, [1].s.a = 98, [0 ... 3].s.b = 2 };
	return a[1].s.a;
}

int union_range_single_range_zero(void)
{
	union u_sw a[4] = { [0 ... 3].x = 141, [1].s.a = 98, [0 ... 3].s.b = 2 };
	return a[2].s.a;
}

int union_range_nested_init(void)
{
	struct s_wrap_u a[2] = { [0].u.s.a = 97, [0 ... 1] = { .u.x = 142 }, [0].u.s.b = 2 };
	return a[0].u.s.a;
}

int union_2d_range_switch(void)
{
	union u_sw a[3][3] = { [1][1].x = 143, [0 ... 2][0 ... 2].s.b = 2 };
	return a[1][1].s.a;
}

int union_large_range_switch(void)
{
	union u_sw a[100001] = { [0 ... 100000].x = 144, [1].s.a = 96, [0 ... 100000].s.b = 2 };
	return a[50000].s.a;
}

int union_9d_point_then_range(void)
{
	union u_sw u9d_a[2][2][2][2][2][2][2][2][2] = {
		[0][0][0][0][0][0][0][0][0].x = 145,
		[0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1].s.b = 2,
	};
	return u9d_a[0][0][0][0][0][0][0][0][0].s.a;
}

int union_9d_range_then_point(void)
{
	union u_sw u9d_b[2][2][2][2][2][2][2][2][2] = {
		[0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1][0 ... 1].x = 146,
		[0][0][0][0][0][0][0][0][0].s.b = 2,
	};
	return u9d_b[0][0][0][0][0][0][0][0][0].s.a;
}

struct outer_wa { union u_sw u; int k; };
struct top_wa { struct outer_wa o; };

int union_whole_struct_override(struct outer_wa src)
{
	struct top_wa twa = {
		.o.u.x = 1,
		.o = src,
		.o.u.s.a = 2,
	};
	return twa.o.u.s.b;
}

/*
 * check-name: order of overriding initializers
 * check-command: test-linearize -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-pattern(8): ret\\.32 *%arg2
 * check-output-pattern(3): ret\\.32 *%arg1
 * check-output-pattern(2): ret\\.32 *\\$6$
 * check-output-pattern(1): call\\.32 .* side_fn
 * check-output-contains: add\\.32 .*, \\$1$
 * check-output-contains: store\\.32 *%arg1 -> 20\\[v\\]
 * check-output-contains: store\\.64 *\\$0 -> 16\\[v\\]
 * check-output-contains: store\\.64 *\\$0 -> 0\\[u\\]
 * check-output-contains: store\\.64 *\\$0 -> 16\\[a\\]
 * check-output-contains: store\\.64 *\\$0 -> 32\\[a\\]
 * check-output-contains: store\\.64 *\\$0 -> 0\\[u9d_a\\]
 * check-output-contains: store\\.64 *\\$0 -> 0\\[u9d_b\\]
 * check-output-excludes: store\\.64 *\\$0 -> 0\\[twa\\]
 * check-output-contains: store\\.64 *\\$0 -> 0\\[%r
 * check-output-contains: store\\.32 *\\$6 -> 0\\[%r
 * check-output-contains: ret\\.32 *\\$7$
 * check-output-contains: ret\\.32 *\\$14$
 * check-output-contains: ret\\.32 *\\$42$
 * check-output-contains: ret\\.32 *\\$74$
 * check-output-contains: ret\\.32 *\\$89$
 * check-output-contains: ret\\.32 *\\$98$
 * check-output-contains: ret\\.32 *\\$99$
 * check-output-excludes: ret\\.32 *\\$5$
 * check-output-excludes: ret\\.32 *\\$72$
 * check-output-excludes: ret\\.32 *\\$88$
 * check-output-excludes: ret\\.32 *\\$137$
 * check-output-excludes: ret\\.32 *\\$138$
 * check-output-excludes: ret\\.32 *\\$141$
 * check-output-excludes: ret\\.32 *\\$142$
 * check-output-excludes: ret\\.32 *\\$143$
 * check-output-excludes: ret\\.32 *\\$144$
 * check-output-excludes: ret\\.32 *\\$145$
 * check-output-excludes: ret\\.32 *\\$146$
 * check-output-excludes: add\\.32 .*, \\$7$
 *
 * check-error-start
init-override-order.c:84:18: warning: division by zero
init-override-order.c:89:18: warning: division by zero
init-override-order.c:95:18: warning: division by zero
init-override-order.c:100:38: warning: division by zero
 * check-error-end
 */
