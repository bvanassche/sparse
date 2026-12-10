/*
 * Parse-time probes of uneval_decl locals (auto / constexpr) must evaluate on
 * cloned probe ASTs so the live AST stays unlowered until live evaluation runs
 * against the final tag layout.
 */
int test_generic_auto(void)
{
	enum e1 : unsigned char;
	struct box1 { char pad; enum e1 e; };
	int r = _Generic(1, int: ({
		auto x = (struct box1){ .pad = 1, .e = (enum e1)2 };
		enum { N = sizeof(x) };
		(void)N;
		x.e;
	}));
	enum e1 : unsigned char { E1 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_bce_auto(void)
{
	enum e2 : unsigned char;
	struct box2 { char pad; enum e2 e; };
	int r = __builtin_choose_expr(1, ({
		auto x = (struct box2){ .pad = 1, .e = (enum e2)2 };
		enum { N = sizeof(x) };
		(void)N;
		x.e;
	}), 0);
	enum e2 : unsigned char { E2 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_vla_auto(int n)
{
	enum e3 : unsigned char;
	struct box3 { char pad; enum e3 e; };
	int r = (int)sizeof(char[({
		auto x = (struct box3){ .pad = 1, .e = (enum e3)2 };
		enum { N = sizeof(x) };
		(void)N;
		n + x.e;
	})]);
	enum e3 : unsigned char { E3 = 1 } __attribute__((aligned(16)));
	return r;
}

int test_generic_ce(void)
{
	enum e4 : unsigned char;
	struct box4 { char pad; enum e4 e; };
	int r = _Generic(1, int: ({
		constexpr struct box4 x = { .pad = 1, .e = (enum e4)2 };
		enum { N = x.pad };
		(void)N;
		x.e;
	}));
	enum e4 : unsigned char { E4 = 1 } __attribute__((aligned(16)));
	enum { S = sizeof(struct box4) };
	(void)S;
	return r;
}

enum e_file : unsigned char;
struct box_file { char pad; enum e_file e; };
int test_file_scope_enum(void)
{
	int r = _Generic(1, int: ({
		auto x = (struct box_file){ .pad = 1, .e = (enum e_file)2 };
		enum { N = sizeof(x) };
		(void)N;
		x.e;
	}));
	return r;
}
enum e_file : unsigned char { EF = 1 } __attribute__((aligned(16)));

int test_generic_auto_member(int m)
{
	enum e5 : unsigned char;
	struct box5 { char pad; enum e5 e; };
	int r = _Generic(1, int: ({
		auto y = ((struct box5){ .pad = 1, .e = (enum e5)m }).e;
		enum { N = sizeof(y) };
		(void)N;
		y;
	}));
	enum e5 : unsigned char { E5 = 1 } __attribute__((aligned(16)));
	return r;
}

/*
 * check-name: reexam-uneval-stale-pos
 * check-command: test-linearize -std=gnu23 -Wno-decl -Wno-vla $file
 *
 * check-output-ignore
 * check-output-pattern(4): store\\.8 *\\$2 -> 16\\[<anon
 * check-output-contains: ret\\.32 *\\$2$
 * check-output-excludes: store\\.8 .* -> 1\\[<anon
 * check-output-excludes: ret\\.32 *\\$0$
 */
