/*
 * Empty nested initializers ({} and { 0 }) must be flattened just like
 * non-empty ones so consumers such as test-parsing and compile never see
 * an unflattened EXPR_POS wrapping an EXPR_INITIALIZER.
 */
struct inner {
	int a;
};

struct outer {
	int x;
	struct inner in;
};

struct deep_b {
	int y;
	struct inner c;
};

struct deep_a {
	int x;
	struct deep_b b;
};

static int a2d[2][2] = { [1] = { 0 } };
static int c89_static[2][3] = { { 0 } };
static int gnu_empty[2][2] = { [1] = {} };

void f(void)
{
	struct outer o1 = { .x = 1, .in = { 0 } };
	struct outer o2 = { .x = 1, .in = {} };
	struct deep_a d = { .x = 1, .b = { .c = { 0 } } };
	int c89_local[2][3] = { { 0 } };

	(void)o1;
	(void)o2;
	(void)d;
	(void)c89_local;
	(void)a2d;
	(void)c89_static;
	(void)gnu_empty;
}

/*
 * check-name: expand-empty-nested-init-parse
 * check-command: test-parsing -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: void extern \\[addressable\\] \\[toplevel\\] f(
 * check-output-contains: insert v1 at
 * check-output-excludes: insert v0
 */
