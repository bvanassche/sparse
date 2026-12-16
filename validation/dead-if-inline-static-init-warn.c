/*
 * Expanding a call to a static inline helper inside a dead constant if (0)
 * branch must not mutate init_expanded, init_override_checked, or initializer
 * AST nodes of shared static locals / static compound literals under
 * suppress_warnings > 0, or later live calls silently lose expand-time
 * warnings.
 */
struct S {
	int a;
	int b;
};

static inline int helper_override(void);
static inline int helper_trunc(void);
static inline int helper_cl(void);

int f1_dead(void)
{
	if (0)
		return helper_override() + helper_trunc() + helper_cl();
	return 0;
}

static inline int helper_override(void)
{
	static struct S s = { .a = 1, .a = 2 };

	return s.a;
}

static inline int helper_trunc(void)
{
	static unsigned char c = (unsigned char)0x1234;

	return c;
}

static inline int helper_cl(void)
{
	return ((static const struct S){ .a = 1, .a = 2 }).a;
}

int (*p1)(void) = helper_override;
int (*p2)(void) = helper_trunc;
int (*p3)(void) = helper_cl;

int f2_live(void)
{
	return helper_override() + helper_trunc() + helper_cl();
}

/*
 * check-name: dead-if-inline-static-init-warn
 * check-command: sparse -m64 -std=gnu23 -Woverride-init -Wcast-truncate -Wno-decl $file
 *
 * check-error-start
dead-if-inline-static-init-warn.c:26:32: warning: Initializer entry defined twice
dead-if-inline-static-init-warn.c:26:40:   also defined here
dead-if-inline-static-init-warn.c:33:49: warning: cast truncates bits from constant value (1234 becomes 34)
dead-if-inline-static-init-warn.c:40:43: warning: Initializer entry defined twice
dead-if-inline-static-init-warn.c:40:51:   also defined here
 * check-error-end
 */
