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

/*
 * check-name: order of overriding initializers
 * check-command: test-linearize -Wno-decl -Wno-override-init $file
 *
 * check-output-ignore
 * check-output-excludes: ret\.32 *%arg2
 * check-output-pattern(1): ret\.32 *%arg1
 * check-output-excludes: add\.32 .*%arg1, \$42$
 * check-output-contains: store\.64 *\$0 -> 0\\[u\\]
 * check-output-contains: store\.64 *\$0 -> 16\\[a\\]
 * check-output-contains: store\\.64 *\\$0 -> 32\\[a\\]
 * check-output-contains: store\\.64 *\\$0 -> 0\\[u9d_a\\]
 * check-output-contains: store\\.64 *\\$0 -> 0\\[u9d_b\\]
 * check-output-contains: store\\.64 *\\$0 -> 0\\[%r
 * check-output-contains: ret\\.32 *\\$98$
 * check-output-contains: ret\\.32 *\\$99$
 * check-output-excludes: ret\\.32 *\\$137$
 * check-output-excludes: ret\\.32 *\\$138$
 * check-output-excludes: ret\\.32 *\\$141$
 * check-output-excludes: ret\\.32 *\\$143$
 * check-output-excludes: ret\\.32 *\\$144$
 * check-output-excludes: ret\\.32 *\\$145$
 * check-output-excludes: ret\\.32 *\\$146$
 */
