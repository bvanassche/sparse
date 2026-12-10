struct in { int a, b; };
struct S { int p; struct in s1; };
struct T { struct in s; };
struct S3 { int a, b, c; };
struct BF { unsigned char a; unsigned int b:3; };
struct empty { };
struct S_empty { int a; int b; struct empty e; };
union U_part {
	struct { short a, b; } s;
	struct { short pad; struct { short c, d; } t; } u2;
};
struct N3 { int m0; };
struct N4 { long m0; int m1; struct { int a0; int a1; }; int m3; };
struct N2 { struct N3 m0; struct N4 m1; short m2[4]; int m3; };
struct N1 { struct N2 m0; };

/* The initializer that has been specified last for a member wins. */
constexpr struct S v = { .s1 = { .b = 1, .a = 6 }, .s1.a = 5 };
_Static_assert(v.s1.a == 5, "nested initializer, then member");
_Static_assert(v.s1.b == 1, "nested initializer, other member");
constexpr struct S v2 = { .s1 = { .a = 6, .b = 1 }, .s1.a = 5 };
_Static_assert(v2.s1.a == 5, "first member, then override");
constexpr struct S w = { .s1.a = 5, .s1 = { .b = 1, .a = 6 } };
_Static_assert(w.s1.a == 6, "member, then nested initializer");
constexpr struct S x = { .s1 = { .b = 1 }, .s1.b = 2 };
_Static_assert(x.s1.b == 2, "nested initializer, then second member");
constexpr struct S y = { .s1.b = 2, .s1 = { .b = 1 } };
_Static_assert(y.s1.b == 1, "second member, then nested initializer");
constexpr struct S z = { .p = 1, .p = 2 };
_Static_assert(z.p == 2, "scalar member twice");
constexpr struct S q = { .p = 1, .s1 = { 3 }, .s1.a = 9 };
_Static_assert(q.s1.a == 9, "positional nested initializer, then member");
constexpr struct T t1 = { .s.b = 5, .s = { .a = 1, .b = 6 } };
_Static_assert(t1.s.b == 6, "second member, then full nested initializer");
constexpr struct T t2 = { .s.b = 5, .s = { .a = 1 } };
_Static_assert(t2.s.a == 1 && t2.s.b == 0, "nested initializer after second member");
constexpr struct T t3 = { .s = { .a = 2, .b = 3 }, .s = { .b = 1 } };
_Static_assert(t3.s.a == 0 && t3.s.b == 1, "nested initializer twice");
union U_zero { struct in s; long long raw; };
constexpr union U_zero cu_zero = { .s = { 10, 20 }, .s = { .a = 1 } };
_Static_assert(cu_zero.s.a == 1 && cu_zero.s.b == 0, "union partial nested override");
constexpr struct in ca_zero[4] = { [2].b = 7, [0 ... 3] = { .a = 1 } };

/* A bit-field sharing a byte offset must not hide the preceding member. */
constexpr struct BF bf1 = { .a = 34, .b = 5 };
_Static_assert(bf1.a == 34, "char before bit-field");
constexpr struct BF bf2 = { .b = 5, .a = 34 };
_Static_assert(bf2.a == 34, "bit-field before char");

/* A zero-sized member listed first must not stop constant lookup. */
constexpr struct S_empty se = { .e = {}, .a = 1, .b = 2 };
_Static_assert(se.a == 1 && se.b == 2, "empty member before scalars");

/* Overlapping union members must resolve in specification order. */
constexpr union U_part cu = { .u2.t = { 55, 77 }, .s = { 1, 56 } };
_Static_assert(cu.s.b == 56, "overlapping union members");

/* Repeated constant lookups of an overridden nested initializer. */
constexpr struct N1 cn = { .m0 = { .m1 = { .m1 = 29 } }, .m0.m1 = { 31, 32 } };
_Static_assert(cn.m0.m1.m1 == 32, "nested override lookup 1");
_Static_assert(cn.m0.m1.m1 == 32, "nested override lookup 2");

/* Empty or universal-zero nested initializer overridden by a member. */
constexpr struct S ce_override_empty = { .p = 1, .s1 = {}, .s1.a = 7 };
_Static_assert(ce_override_empty.s1.a == 7, "empty nested then member");
constexpr struct S ce_override_zero = { .p = 1, .s1 = { 0 }, .s1.a = 9 };
_Static_assert(ce_override_zero.s1.a == 9, "zero nested then member");
constexpr struct S3 ce_override_by_empty = { .a = 1, .b = 7, .b = {} };
_Static_assert(ce_override_by_empty.b == 0, "member then empty init");

/* Each function below divides by zero iff the right element is found. */
constexpr int a[4] = { [2 ... 3] = 57, [0 ... 3] = 34 };
constexpr int b[4] = { [1 ... 2] = 5, [0 ... 1] = 6 };
constexpr int c[4] = { [0 ... 3] = 1, [2] = 5 };
constexpr int d[4] = { [2] = 26, [1 ... 3] = 72 };
constexpr int e[4] = { [0] = 7, [0] = {} };
constexpr struct S3 cs[2] = { [1].b = 7, [0 ... 1].c = 5 };
constexpr short cm[3][2] = { [2] = { 55 }, [1 ... 2][0 ... 0] = 56 };
constexpr _Bool ba1[4] = { [2] = 0, [0 ... 3] = 1 };
constexpr _Bool ba2[4] = { [2] = 0, [1 ... 2] = 1 };
union UB { _Bool b[4]; struct { _Bool b0, b1, b2, b3; }; };
static const union UB ub1 = { .b = { [2] = 0, [0 ... 3] = 1 } };
int fa(void) { return 1 / (a[2] - 34); }
int fb1(void) { return 1 / (b[1] - 6); }
int fb2(void) { return 1 / (b[2] - 5); }
int fc1(void) { return 1 / (c[1] - 1); }
int fc2(void) { return 1 / (c[2] - 5); }
int fd(void) { return 1 / (d[2] - 72); }
int fe(void) { return 1 / e[0]; }
int fcs(void) { return 1 / (cs[1].b - 7); }
int fcm_ok(void) { return 1 / (cm[2][0] - 55); }
int fcm_div0(void) { return 1 / (cm[2][0] - 56); }
int fbf(void) { struct BF s = { .a = 0, .b = 1 }; return 1 / s.a; }
int fba1_ok(void) { return 1 / ba1[2]; }
int fba1_div0(void) { return 1 / (ba1[2] - 1); }
int fba2_ok(void) { return 1 / ba2[2]; }
int fba2_div0(void) { return 1 / (ba2[2] - 1); }
int fub1_ok(void) { return 1 / ub1.b2; }
int fub1_div0(void) { return 1 / (ub1.b2 - 1); }
int fca_zero_div0(void) { return 1 / ca_zero[2].b; }

/* Switching union members invalidates earlier members for constant folding. */
union U_sw { struct in s; int x; };
constexpr union U_sw cu_sw = { .s = { 1, 2 }, .x = 3 };
_Static_assert(cu_sw.x == 3, "switched union active member");
static const union U_sw su_sw = { .s = { 1, 2 }, .x = 3 };
int fsu_sw_no_div0(void) { return 1 / (su_sw.s.b - 2); }

constexpr union U_sw cu_same = { .s.b = 2, .s.a = 1 };
_Static_assert(cu_same.s.a == 1 && cu_same.s.b == 2, "same union member");

union U_disj { struct { int pad, b; } s; int x; };
constexpr union U_disj cu_disj1 = { .s.b = 2, .x = 3 };
_Static_assert(cu_disj1.x == 3, "disjoint union switch x");
int fcu_disj1_no_div0(void) { return 1 / (cu_disj1.s.b - 2); }
constexpr union U_disj cu_disj2 = { .x = 3, .s.b = 2 };
_Static_assert(cu_disj2.s.pad == 0 && cu_disj2.s.b == 2, "disjoint union switch s");

struct WrapU { int p; union U_sw u; int q; };
constexpr struct WrapU cw_u = { .p = 10, .u = { .s = { 1, 2 }, .x = 3 }, .q = 20 };
_Static_assert(cw_u.p == 10 && cw_u.u.x == 3 && cw_u.q == 20, "nested switched union");
int fcw_u_no_div0(void) { return 1 / (cw_u.u.s.b - 2); }

/* Range initializer wrapping flattened nested struct must not clobber siblings. */
struct MidRange { int pad; struct in s; };
constexpr struct MidRange cmr[4] = {
	[2].pad = 77,
	[0 ... 3].s = { .a = 1, .b = 2 },
};
int fcmr_pad_ok(void) { return 1 / cmr[2].pad; }
int fcmr_pad_div0(void) { return 1 / (cmr[2].pad - 77); }
int fcmr_s_div0(void) { return 1 / (cmr[2].s.b - 2); }

/* Multi-level, anonymous, nested, array, and empty-member union overrides. */
constexpr struct WrapU cw_u_deep = { .p = 5, .u.x = 3, .u.s.b = 2, .q = 6 };
_Static_assert(cw_u_deep.p == 5 && cw_u_deep.u.s.a == 0 &&
	       cw_u_deep.u.s.b == 2 && cw_u_deep.q == 6, "deep union switch");

constexpr struct WrapU cw_u_inact = { .u.s = { 1, 2 }, .u.x = 3 };
int fcw_u_inact_no_div0(void) { return 1 / (cw_u_inact.u.s.b - 2); }

struct WrapAnonU { int p; union { struct in s; int x; }; };
constexpr struct WrapAnonU cwa = { .p = 9, .s = { 1, 2 }, .x = 3 };
_Static_assert(cwa.p == 9 && cwa.x == 3, "anon union switch");
int fcwa_no_div0(void) { return 1 / (cwa.s.b - 2); }

union UNest { union { struct in s; int x; } inner; long long ll; };
constexpr union UNest cun = { .inner.s = { 1, 2 }, .inner.x = 3 };
_Static_assert(cun.inner.x == 3, "nested union switch");
int fcun_no_div0(void) { return 1 / (cun.inner.s.b - 2); }

constexpr union U_sw cu_arr[4] = { [2].s = { 1, 2 }, [0 ... 3].x = 3 };
int fcu_arr_no_div0(void) { return 1 / (cu_arr[2].s.b - 2); }

constexpr union U_sw cu_arr2[4] = { [0 ... 3].s = { 1, 2 }, [2].x = 3 };
int fcu_arr2_ok_div0(void) { return 1 / (cu_arr2[1].s.b - 2); }
int fcu_arr2_inact_no_div0(void) { return 1 / (cu_arr2[2].s.b - 2); }

struct PairU { union U_sw u1, u2; };
constexpr struct PairU cpair = { .u1.s = { 1, 2 }, .u2.x = 3 };
_Static_assert(cpair.u1.s.a == 1 && cpair.u1.s.b == 2 && cpair.u2.x == 3, "sibling unions");

struct Big3 { int a, b, c; };
union UBig { struct Big3 big; struct in s; };
struct WrapBig { int p; union UBig u; };
constexpr struct WrapBig cwb = { .p = 7, .u.big = { 1, 2, 3 }, .u.s.b = 9 };
_Static_assert(cwb.p == 7 && cwb.u.s.a == 0 && cwb.u.s.b == 9, "big->sm switch");
int fcwb_no_div0(void) { return 1 / (cwb.u.big.c - 3); }

struct EmptyU {};
union UEmpty { struct in s; struct EmptyU e; };
int f_uempty_auto_no_div0(void)
{
	union UEmpty l = { .s = { 1, 2 }, .e = {} };
	return 1 / l.s.b;
}

/* Range union switches with disjoint bit intervals must preserve order. */
struct BigPad { int pad; int tail; };
union UDisjChar { char c; struct BigPad big; };
struct WDisjChar { union UDisjChar u; };
struct BoxDisj { struct WDisjChar arr[2]; };

constexpr struct BoxDisj cbd_ooo = {
	.arr = {
		[0 ... 1].u.big.tail = 2,
		[0].u.c = 1,
	},
};
int fcbd_ooo_c_div0(void) { return 1 / (cbd_ooo.arr[0].u.c - 1); }
int fcbd_ooo_inact_no_div0(void) { return 1 / (cbd_ooo.arr[0].u.big.tail - 2); }

constexpr struct BoxDisj cbd_ord = {
	.arr = {
		[0].u.c = 1,
		[0 ... 1].u.big.tail = 2,
	},
};
int fcbd_ord_pad_div0(void) { return 1 / cbd_ord.arr[0].u.big.pad; }
int fcbd_ord_tail_div0(void) { return 1 / (cbd_ord.arr[0].u.big.tail - 2); }

struct Box2DU { struct { union U_sw u; } arr[2][2]; };
constexpr struct Box2DU cb2d = {
	.arr = {
		[0 ... 1][0 ... 1].u.s.b = 2,
		[0][0].u.x = 1,
	},
};
int fcb2d_x_div0(void) { return 1 / (cb2d.arr[0][0].u.x - 1); }

constexpr struct WDisjChar cbd_disj[3] = {
	[0 ... 1].u.big.tail = 2,
	[2].u.c = 1,
};
int fcbd_disj0_div0(void) { return 1 / (cbd_disj[0].u.big.tail - 2); }
int fcbd_disj2_div0(void) { return 1 / (cbd_disj[2].u.c - 1); }

/* Whole-aggregate non-brace and non-const braced overrides drop prior union state. */
struct OuterWA { union U_sw u; int k; };
struct TopWA { struct OuterWA o; };
struct TopWAArr { struct OuterWA arr[2]; };
static constexpr struct OuterWA csrc_wa = { .u.s = { 10, 20 }, .k = 30 };
static constexpr struct TopWA twa_dead = {
	.o.u.x = 1,
	.o = csrc_wa,
	.o.u.s.a = 2,
};
int ftwa_dead_no_div0(void) { return 1 / twa_dead.o.u.s.b; }

int ftwa_local_no_div0(void)
{
	struct TopWA t = {
		.o.u.x = 1,
		.o = { .u.s = { 10, 20 }, .k = 30 },
		.o.u.s.a = 2,
	};
	return 1 / t.o.u.s.b;
}

static constexpr struct TopWAArr twaa_dead = {
	.arr = {
		[0].u.x = 1,
		[0 ... 1] = csrc_wa,
		[0].u.s.a = 2,
	},
};
int ftwaa_dead_no_div0(void) { return 1 / twaa_dead.arr[0].u.s.b; }

union UEmptyDiv0 {
	struct { int a; int b; } s;
	struct { int x; float f; } t;
};
static constexpr union UEmptyDiv0 u_empty_def = {};
static constexpr union UEmptyDiv0 u_part_s = { .s = { .a = 1 } };
static constexpr union UEmptyDiv0 u_part_t = { .t = { .x = 1 } };

int f_u_empty_first_div0(void) { return 1 / u_empty_def.s.b; }
float f_u_empty_second_no_div0(void) { return 1.0f / u_empty_def.t.f; }
int f_u_part_first_div0(void) { return 1 / u_part_s.s.b; }
float f_u_part_inactive_no_div0(void) { return 1.0f / u_part_s.t.f; }
float f_u_part_active_div0(void) { return 1.0f / u_part_t.t.f; }

/*
 * check-name: constexpr initializer with overridden members
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-override-init $file
 *
 * check-error-start
constexpr-init-override.c:83:25: warning: division by zero
constexpr-init-override.c:84:26: warning: division by zero
constexpr-init-override.c:85:26: warning: division by zero
constexpr-init-override.c:86:26: warning: division by zero
constexpr-init-override.c:87:26: warning: division by zero
constexpr-init-override.c:88:25: warning: division by zero
constexpr-init-override.c:89:25: warning: division by zero
constexpr-init-override.c:90:26: warning: division by zero
constexpr-init-override.c:92:31: warning: division by zero
constexpr-init-override.c:93:60: warning: division by zero
constexpr-init-override.c:95:32: warning: division by zero
constexpr-init-override.c:97:32: warning: division by zero
constexpr-init-override.c:99:32: warning: division by zero
constexpr-init-override.c:100:36: warning: division by zero
constexpr-init-override.c:131:36: warning: division by zero
constexpr-init-override.c:132:34: warning: division by zero
constexpr-init-override.c:156:39: warning: division by zero
constexpr-init-override.c:190:38: warning: division by zero
constexpr-init-override.c:199:40: warning: division by zero
constexpr-init-override.c:200:41: warning: division by zero
constexpr-init-override.c:209:35: warning: division by zero
constexpr-init-override.c:215:38: warning: division by zero
constexpr-init-override.c:216:38: warning: division by zero
constexpr-init-override.c:257:43: warning: division by zero
constexpr-init-override.c:259:42: warning: division by zero
constexpr-init-override.c:261:48: warning: division by zero
 * check-error-end
 */
