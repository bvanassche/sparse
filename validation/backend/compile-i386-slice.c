/*
 * Member access on rvalue aggregates lowers to EXPR_SLICE; compile-i386 must
 * evaluate expr->base (preserving side effects/calls) and extract the sliced
 * member or bitfield instead of silently dropping the expression.
 */
struct S12 {
	unsigned int a, b, c;
};

struct BF {
	unsigned a : 5;
	int b : 6;
	unsigned c : 21;
};

extern struct S12 make_s12(int x);
extern struct BF make_bf(int x);

unsigned int get_b(int x)
{
	return make_s12(x).b;
}

unsigned int get_cond_b(int c, struct S12 a, struct S12 b)
{
	return (c ? a : b).b;
}

unsigned int get_assign_b(struct S12 x)
{
	struct S12 y;

	return (y = x).b;
}

int get_bf_b(int x)
{
	return make_bf(x).b;
}

unsigned int get_bf_c(int x)
{
	return make_bf(x).c;
}

/*
 * check-name: compile-i386-slice
 * check-command: compile -m32 -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^get_b:
 * check-output-contains: call[[:space:]]*make_s12
 * check-output-contains: ^get_cond_b:
 * check-output-contains: ^get_assign_b:
 * check-output-contains: ^get_bf_b:
 * check-output-contains: call[[:space:]]*make_bf
 * check-output-contains: shll[[:space:]]*\\$21,
 * check-output-contains: sarl[[:space:]]*\\$26,
 * check-output-contains: ^get_bf_c:
 * check-output-contains: shrl[[:space:]]*\\$3,
 * check-output-contains: andl[[:space:]]*\\$2097151,
 */
