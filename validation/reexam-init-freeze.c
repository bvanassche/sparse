/*
 * Once an aggregate initializer has been lowered to EXPR_POS byte offsets,
 * completing a referenced C23 fixed-type enum with aligned(N) must not
 * retroactively re-lay out the aggregate and invalidate those offsets.
 */
enum late_e : unsigned char;

struct box {
	char pad;
	enum late_e e;
	char c1, c2;
	char x;
};

struct outer {
	struct box b0;
	struct box b1;
};

static constexpr struct box g_ce = {
	.pad = 1, .e = 4, .c1 = 2, .c2 = 3, .x = 99
};
static constexpr struct box g_arr[2] = {
	{ 1, 4, 2, 3, 99 },
	{ 5, 6, 7, 8, 10 },
};
static constexpr struct outer g_out = {
	.b0 = { 1, 4, 2, 3, 99 },
	.b1 = { 5, 6, 7, 8, 10 },
};

enum {
	PRE_E = g_ce.e,
	PRE_ARR = g_arr[1].pad,
	PRE_OUT = g_out.b1.e,
};
_Static_assert(PRE_E == 4, "pre e");
_Static_assert(PRE_ARR == 5, "pre arr");
_Static_assert(PRE_OUT == 6, "pre out");

enum late_e : unsigned char { LATE_A = 1 } __attribute__((aligned(4)));

enum {
	POST_ARR_PAD = g_arr[1].pad,
	POST_ARR_E = g_arr[1].e,
};
_Static_assert(g_ce.e == 4, "post e");
_Static_assert(g_ce.x == 99, "post x");
_Static_assert(POST_ARR_PAD == 5, "post arr pad");
_Static_assert(POST_ARR_E == 6, "post arr e");
_Static_assert(g_out.b1.e == 6, "post out b1.e");

int read_all(void)
{
	return (100 / (g_ce.e - 99)) + (100 / g_ce.e) +
	       (100 / (g_arr[1].pad - 8)) + g_out.b1.e;
}

/*
 * check-name: reexam-init-freeze
 * check-command: sparse -std=gnu23 -Woverride-init -Wno-decl $file
 */
