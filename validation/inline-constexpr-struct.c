/*
 * Copying a static inline function whose constexpr aggregate local was already
 * evaluated during parse (lowering its EXPR_INITIALIZER to EXPR_POS entries)
 * must preserve sym->evaluated = 1 instead of re-running evaluate_initializer()
 * on already-lowered EXPR_POS entries.
 */
struct gs {
	int x;
	int y;
};

static inline int outer_global_ce(void)
{
	constexpr struct gs c = { .x = 1, .y = 2 };
	_Static_assert(c.y == 2, "y");
	struct gs v = c;
	return v.x + v.y;
}

int f_ce_struct(void)
{
	return outer_global_ce();
}

static inline int outer_nested_ce(void)
{
	constexpr struct { int a; struct gs g; } n = { .a = 4, .g = { .x = 2, .y = 3 } };
	_Static_assert(n.g.y == 3, "ny");
	return n.a + n.g.x + n.g.y;
}

int f_ce_nested(void)
{
	return outer_nested_ce();
}

/*
 * check-name: inline-constexpr-struct
 * check-command: test-linearize -std=gnu23 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ret\\.32 *\\$3$
 * check-output-contains: ret\\.32 *\\$9$
 * check-output-excludes: ret\\.32 *\\$1$
 */
