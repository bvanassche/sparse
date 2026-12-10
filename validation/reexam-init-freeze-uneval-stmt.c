/*
 * Dead auto / __auto_type / constexpr locals declared inside unevaluated
 * statement expressions (sizeof / typeof) and for-init headers must not
 * freeze aggregate layouts, while live outer auto variables referenced from
 * unevaluated contexts still freeze layouts.
 */
enum e_auto : unsigned char;
struct box_auto { char pad; enum e_auto e; };
int test_stmt_auto(void)
{
	enum { T = sizeof(({ auto x = (struct box_auto){ .pad = 1, .e = (enum e_auto)2 }; x; })) };
	return T;
}
enum e_auto : unsigned char { EAUTO = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_auto) == 16 && sizeof(struct box_auto) == 32, "stmt_auto");

enum e_to : unsigned char;
struct box_to { char pad; enum e_to e; };
int test_typeof_stmt_autotype(void)
{
	typedef __typeof__(({ __auto_type x = (struct box_to){ .pad = 1, .e = (enum e_to)2 }; x; })) t;
	enum { T = sizeof(t) };
	return T;
}
enum e_to : unsigned char { ETO = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_to) == 16 && sizeof(struct box_to) == 32, "typeof_stmt_auto");

enum e_for : unsigned char;
struct box_for { char pad; enum e_for e; };
int test_for_auto(void)
{
	enum { T = sizeof(({
		for (auto i = (struct box_for){ .pad = 1, .e = (enum e_for)2 }; 0; )
			;
		0;
	})) };
	return T;
}
enum e_for : unsigned char { EFOR = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_for) == 16 && sizeof(struct box_for) == 32, "for_auto");

enum e_sa : unsigned char;
struct box_sa { char pad; enum e_sa e; };
int test_static_auto_stmt(void)
{
	enum { T = sizeof(({ static auto x = (struct box_sa){ .pad = 1, .e = (enum e_sa)2 }; x; })) };
	return T;
}
enum e_sa : unsigned char { ESA = 1 } __attribute__((aligned(16)));
_Static_assert(_Alignof(struct box_sa) == 16 && sizeof(struct box_sa) == 32, "static_auto_stmt");

int test_dead_auto_chain_and_ce(void)
{
	enum e_ch : unsigned char;
	struct box_ch { char pad; enum e_ch e; };
	enum { S1 = sizeof(({
		auto y = (struct box_ch){ .pad = 1, .e = (enum e_ch)2 };
		auto z = y;
		__typeof__(z) w;
		w;
	})) };
	enum e_ch : unsigned char { ECH = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_ch) == 16 && sizeof(struct box_ch) == 32, "dead_auto_chain");

	enum e_ce : unsigned char;
	struct box_ce { char pad; enum e_ce e; };
	enum { S2 = sizeof(({
		constexpr struct box_ce x = { .pad = 1, .e = (enum e_ce)2 };
		x;
	})) };
	enum e_ce : unsigned char { ECE = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_ce) == 16 && sizeof(struct box_ce) == 32, "dead_ce_stmt");
	return S1 + S2;
}

/* Positive controls: live outer auto variables must still freeze layouts. */
int test_outer_auto_controls(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	auto x1 = (struct box1){ .pad = 1, .e = (enum e1)2 };
	enum { S1 = sizeof(x1) };
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box1) == 1 && sizeof(struct box1) == 2, "outer_local_auto");

	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	auto x2 = (struct box2){ .pad = 1, .e = (enum e2)2 };
	enum { S2 = sizeof(({ auto y = x2; y; })) };
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box2) == 1 && sizeof(struct box2) == 2, "outer_in_stmt");
	return x1.e + S1 + x2.e + S2;
}

/*
 * Parse-time references (enum, _Static_assert, typeof) to dead auto /
 * constexpr locals inside unevaluated statement expressions must not freeze
 * layouts, while live chosen _Generic / __builtin_choose_expr and live VLA
 * sizeof operands still freeze layouts.
 */
int test_parse_time_uneval_refs(int n)
{
	int r = 0;

	enum ep1 : unsigned char;
	struct box_p1 { char pad; enum ep1 e; };
	r += (int)sizeof(({
		auto x = (struct box_p1){ .pad = 1 };
		enum { N = sizeof(x) };
		N;
	}));
	enum ep1 : unsigned char { EP1 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p1) == 16 && sizeof(struct box_p1) == 32, "parse_sizeof_auto_enum");

	enum ep2 : unsigned char;
	struct box_p2 { char pad; enum ep2 e; };
	r += (int)sizeof(({
		constexpr struct box_p2 x = { .pad = 1 };
		typeof(int[x.pad]) arr;
		_Static_assert(x.pad == 1, "parse_ce_sa");
		(int)sizeof(arr);
	}));
	enum ep2 : unsigned char { EP2 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p2) == 16 && sizeof(struct box_p2) == 32, "parse_sizeof_ce");

	enum ep3 : unsigned char;
	struct box_p3 { char pad; enum ep3 e; };
	r += _Generic(0, double: ({
		auto x = (struct box_p3){ .pad = 1 };
		enum { N = sizeof(x) };
		N;
	}), int: 1);
	enum ep3 : unsigned char { EP3 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p3) == 16 && sizeof(struct box_p3) == 32, "parse_unchosen_generic");

	enum ep4 : unsigned char;
	struct box_p4 { char pad; enum ep4 e; };
	r += __builtin_choose_expr(0, ({
		auto x = (struct box_p4){ .pad = 1 };
		enum { N = sizeof(x) };
		N;
	}), 1);
	enum ep4 : unsigned char { EP4 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p4) == 16 && sizeof(struct box_p4) == 32, "parse_unchosen_bce");

	enum ep5 : unsigned char;
	struct box_p5 { char pad; enum ep5 e; };
	r += __builtin_constant_p(({
		auto x = (struct box_p5){ .pad = 1 };
		enum { N = sizeof(x) };
		N;
	}));
	enum ep5 : unsigned char { EP5 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p5) == 16 && sizeof(struct box_p5) == 32, "parse_bcp_stmt");

	enum ep6 : unsigned char;
	struct box_p6 { char pad; enum ep6 e; };
	r += (int)sizeof(({
		for (auto x = (struct box_p6){ .pad = 1 }; 0; ) {
			enum { N = sizeof(x) };
			(void)N;
		}
		0;
	}));
	enum ep6 : unsigned char { EP6 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p6) == 16 && sizeof(struct box_p6) == 32, "parse_for_init");

	enum ep7 : unsigned char;
	struct box_p7 { char pad; enum ep7 e; };
	typedef typeof(({
		auto x = (struct box_p7){ .pad = 1 };
		enum { N = sizeof(x) };
		N;
	})) t_p7;
	r += (int)sizeof(t_p7);
	enum ep7 : unsigned char { EP7 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p7) == 16 && sizeof(struct box_p7) == 32, "parse_typeof_stmt");

	enum ep8 : unsigned char;
	struct box_p8 { char pad; enum ep8 e; };
	auto r8 = sizeof(char (*)[({
		auto x = (struct box_p8){ .pad = 1 };
		enum { N = sizeof(x) };
		n + N;
	})]);
	_Static_assert(sizeof(r8) > 0, "eval_r8");
	enum ep8 : unsigned char { EP8 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p8) == 16 && sizeof(struct box_p8) == 32, "parse_dead_vla_ptr");

	/* Positive controls: live chosen branches and live VLAs must freeze. */
	enum ep9 : unsigned char;
	struct box_p9 { char pad; enum ep9 e; };
	auto r9 = _Generic(1, int: ({
		auto x = (struct box_p9){ .pad = 1 };
		enum { N = sizeof(x) };
		x.pad + N;
	}));
	_Static_assert(sizeof(r9) > 0, "eval_r9");
	enum ep9 : unsigned char { EP9 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p9) == 1 && sizeof(struct box_p9) == 2, "live_generic_frozen");

	enum ep10 : unsigned char;
	struct box_p10 { char pad; enum ep10 e; };
	auto r10 = __builtin_choose_expr(1, ({
		auto x = (struct box_p10){ .pad = 1 };
		enum { N = sizeof(x) };
		x.pad + N;
	}), 0);
	_Static_assert(sizeof(r10) > 0, "eval_r10");
	enum ep10 : unsigned char { EP10 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p10) == 1 && sizeof(struct box_p10) == 2, "live_bce_frozen");

	enum ep11 : unsigned char;
	struct box_p11 { char pad; enum ep11 e; };
	auto r11 = sizeof(char[({
		auto x = (struct box_p11){ .pad = 1 };
		enum { N = sizeof(x) };
		n + N;
	})]);
	_Static_assert(sizeof(r11) > 0, "eval_r11");
	enum ep11 : unsigned char { EP11 = 1 } __attribute__((aligned(16)));
	_Static_assert(_Alignof(struct box_p11) == 1 && sizeof(struct box_p11) == 2, "live_vla_frozen");

	return r + (int)r8 + r9 + r10 + (int)r11;
}

/*
 * check-name: reexam-init-freeze-uneval-stmt
 * check-command: sparse -std=gnu23 -Wno-decl -Wno-vla $file
 */
