/*
 * clone_probe_expr_rec() must probe-clone type slots in EXPR_TYPE,
 * EXPR_GENERIC, EXPR_HAS_ATTRIBUTE, and EXPR_OFFSETOF, and
 * type_needs_probe_clone()/probe_clone_type() must clone SYM_FN and
 * unexamined SYM_STRUCT/SYM_UNION types containing typeof/array expressions
 * without breaking pointer-identity matching or hanging on >64-struct
 * translation units with self-referential structs.
 */
struct s_aligned { int a; } __attribute__((aligned(32)));
struct s_plain { int a; };
struct s_off_big { char a[16]; int m; };
struct s_off_small { char a[4]; int m; };

struct outer_arr_s { char a[4]; };
extern struct outer_arr_s *g_outer_arr_p;
_Static_assert(_Generic(g_outer_arr_p, struct outer_arr_s *: 1, default: 2) == 1,
	       "outer struct with constant array preserves identity");

struct outer_typeof_s { typeof(1) a; };
extern struct outer_typeof_s *g_outer_typeof_p;
_Static_assert(_Generic(g_outer_typeof_p, struct outer_typeof_s *: 1, default: 2) == 1,
	       "outer struct with typeof preserves identity");

struct cyclic_tree { struct cyclic_tree *l, *r; typeof(1) v; };
extern struct cyclic_tree *g_tree_p;
_Static_assert(_Generic(g_tree_p, struct cyclic_tree *: 1, default: 2) == 1,
	       "cyclic struct with typeof terminates and preserves identity");

typedef int __attribute__((bitwise)) probe_bw_t;
extern probe_bw_t g_probe_bw;
_Static_assert(_Generic(g_probe_bw, probe_bw_t: 1, default: 2) == 1,
	       "bitwise typedef preserves identity");

int test_probe_expr_type(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	int r = _Generic(1, int: ({
		auto x = __builtin_types_compatible_p(
			typeof(__builtin_choose_expr(sizeof(struct box1) == 32, 0LL, 0)),
			long long);
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_probe_generic_assoc(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	int r = _Generic(1, int: ({
		auto x = _Generic(0LL,
			typeof(__builtin_choose_expr(sizeof(struct box2) == 32, 0LL, 0)): 1,
			default: 2);
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_probe_has_attr_sym(void)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	int r = _Generic(1, int: ({
		auto x = __builtin_has_attribute(
			typeof(__builtin_choose_expr(sizeof(struct box3) == 32,
						     (struct s_aligned){0},
						     (struct s_plain){0})),
			aligned);
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_probe_offsetof_in(void)
{
	enum e4 : unsigned char;
	struct box4 { char pad; enum e4 e; };
	int r = _Generic(1, int: ({
		auto x = (int)__builtin_offsetof(
			typeof(__builtin_choose_expr(sizeof(struct box4) == 32,
						     (struct s_off_big){0},
						     (struct s_off_small){0})),
			m);
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e4 : unsigned char { E4 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_probe_fn_ret(void)
{
	enum e5 : unsigned char;
	struct box5 { char pad; enum e5 e; };
	int r = _Generic(1, int: ({
		auto x = (int)sizeof(((typeof(__builtin_choose_expr(
			sizeof(struct box5) == 32, 0LL, (char)0)) (*)(void))0)());
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e5 : unsigned char { E5 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_probe_fn_param(void)
{
	enum e6 : unsigned char;
	struct box6 { char pad; enum e6 e; };
	int r = _Generic(1, int: ({
		auto x = _Generic(
			(void (*)(typeof(__builtin_choose_expr(
				sizeof(struct box6) == 32, 0LL, 0))))0,
			void (*)(long long): 1,
			default: 2);
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e6 : unsigned char { E6 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_probe_local_struct(void)
{
	enum e8 : unsigned char;
	struct box8 { char pad; enum e8 e; };
	int r = _Generic(1, int: ({
		auto x = ({
			struct local_s {
				typeof(__builtin_choose_expr(
					sizeof(struct box8) == 32, 0LL, 0)) m;
			};
			(int)sizeof(struct local_s);
		});
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e8 : unsigned char { E8 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_probe_union(void)
{
	enum e9 : unsigned char;
	struct box9 { char pad; enum e9 e; };
	int r = _Generic(1, int: ({
		auto x = ({
			union local_u {
				typeof(__builtin_choose_expr(
					sizeof(struct box9) == 32, 0LL, 0)) m;
				char c;
			};
			(int)sizeof(union local_u);
		});
		enum { N = sizeof(x) };
		(void)N;
		x;
	}));
	enum e9 : unsigned char { E9 = 1 } __attribute__((aligned(16)));
	return r;
}

/* >64 distinct structs plus cyclic struct must not hang probe_visit */
#define DEF_S(n) struct many_s_##n { int x; }
#define DEF_S10(p) DEF_S(p##0); DEF_S(p##1); DEF_S(p##2); DEF_S(p##3); DEF_S(p##4); \
		   DEF_S(p##5); DEF_S(p##6); DEF_S(p##7); DEF_S(p##8); DEF_S(p##9)
DEF_S10(0); DEF_S10(1); DEF_S10(2); DEF_S10(3); DEF_S10(4); DEF_S10(5);
DEF_S(60); DEF_S(61); DEF_S(62); DEF_S(63); DEF_S(64);
struct many_tree { struct many_tree *a, *b, *c, *d; };
#define FIELD_S(n) struct many_s_##n *p##n
#define FIELD_S10(p) FIELD_S(p##0); FIELD_S(p##1); FIELD_S(p##2); FIELD_S(p##3); FIELD_S(p##4); \
		     FIELD_S(p##5); FIELD_S(p##6); FIELD_S(p##7); FIELD_S(p##8); FIELD_S(p##9)
struct many_root {
	FIELD_S10(0); FIELD_S10(1); FIELD_S10(2); FIELD_S10(3); FIELD_S10(4); FIELD_S10(5);
	FIELD_S(60); FIELD_S(61); FIELD_S(62); FIELD_S(63); FIELD_S(64);
	struct many_tree *t;
};

int test_probe_many_cyclic(void)
{
	(void)sizeof(char[sizeof(struct many_root *)]);
	return _Generic((struct many_root *)0, struct many_root *: 1, default: 2);
}

static constexpr int ce_arr[2] = { 8, 16 };
static constexpr int ce_arr_desig[3] = { [1] = 8 };
static constexpr struct s_plain ce_s = { 8 };
static constexpr char ce_str[4] = "abc";

int test_probe_static_constexpr(void)
{
	static constexpr int ce_local[2] = { 3, 5 };
	enum e10 : unsigned char;
	struct box10 { char pad; enum e10 e; };
	int r = __builtin_choose_expr(sizeof(struct box10) == 32,
				      (int)sizeof(int[ce_arr[1]]),
				      0);
	int r2 = (int)sizeof(int[ce_arr_desig[1]]) +
		 (int)sizeof(int[ce_s.a]) +
		 (int)sizeof(int[ce_local[1]]) +
		 _Generic(ce_str[0], char: 1, default: 0);
	enum e10 : unsigned char { E10 = 1 } __attribute__((aligned(16)));
	return r + r2;
}

/*
 * check-name: reexam-probe-expr-types
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-pattern(5): ret\\.32 *\\$1$
 * check-output-contains: ret\\.32 *\\$16$
 * check-output-contains: ret\\.32 *\\$149$
 * check-output-pattern(3): ret\\.32 *\\$8$
 * check-output-excludes: ret\\.32 *\\$0$
 * check-output-excludes: ret\\.32 *\\$2$
 * check-output-excludes: ret\\.32 *\\$4$
 */
