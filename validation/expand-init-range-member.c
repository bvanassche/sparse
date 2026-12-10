/*
 * Verify -Woverride-init does not emit false positives for designated array
 * ranges that initialize distinct struct sub-members, while still diagnosing
 * genuine overlaps on the same sub-member.
 */

struct s {
	int a;
	int b;
};

struct nested {
	struct s items[2];
};

struct bf {
	unsigned a : 3;
	unsigned b : 5;
};

/* Disjoint sub-members across ranges: must not warn. */
static struct s ok1[2] = { [0 ... 1].b = 2, [1].a = 1 };
static struct s ok2[2] = { [0 ... 1].b = 2, [0 ... 1].a = 1 };
static struct s ok3[3] = { [0 ... 1].b = 2, [1 ... 2].a = 1 };
static struct nested ok4[2] = { [0 ... 1].items[0 ... 1].b = 2, [1].items[1].a = 1 };
static struct bf ok5[2] = { [0 ... 1].b = 1, [1].a = 2 };

/* Genuine overrides on the same sub-member: must warn. */
static struct s bad1[2] = { [0 ... 1].b = 2, [1].b = 3 };
static struct s bad2[3] = { [0 ... 1].b = 2, [1 ... 2].b = 3 };
static struct nested bad3[2] = { [0 ... 1].items[0 ... 1].b = 2, [1].items[1].b = 3 };
static struct bf bad4[2] = { [0 ... 1].b = 1, [1].b = 2 };

/* Whole-range default of a member at a nonzero offset: must not warn. */
struct wr {
	int pad;
	struct s items[4];
};
static struct wr ok6 = { .items = { [0 ... 3] = { 1, 2 }, [1 ... 2].a = 5 } };

/*
 * check-name: expand-init-range-member
 * check-command: sparse -Woverride-init-all $file
 *
 * check-error-start
expand-init-range-member.c:29:30: warning: Initializer entry defined twice
expand-init-range-member.c:29:47:   also defined here
expand-init-range-member.c:30:30: warning: Initializer entry defined twice
expand-init-range-member.c:30:47:   also defined here
expand-init-range-member.c:31:35: warning: Initializer entry defined twice
expand-init-range-member.c:31:67:   also defined here
expand-init-range-member.c:32:31: warning: Initializer entry defined twice
expand-init-range-member.c:32:48:   also defined here
 * check-error-end
 */
