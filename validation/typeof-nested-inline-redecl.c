/*
 * Nested typeof(type-name) referencing a non-inline redeclaration or forward
 * declaration of a non-promoted inline function inside an unused inline helper
 * must still be deferred until evaluation so unused inline definitions are not
 * accessed or emitted during parsing.
 */
extern inline __attribute__((gnu_inline)) int h_gnu(void)
{
	return 9;
}
extern int h_gnu(void);

static inline int unused_gnu(void)
{
	return (int)sizeof(typeof(typeof(&h_gnu)));
}

static inline int h_static(void)
{
	return 42;
}
static int h_static(void);

static inline int unused_static(void)
{
	return (int)sizeof(typeof(typeof(&h_static)));
}

extern int h_fwd_gnu(void);

static inline int unused_fwd_gnu(void)
{
	return (int)sizeof(typeof(typeof(&h_fwd_gnu)));
}

extern inline __attribute__((gnu_inline)) int h_fwd_gnu(void)
{
	int *p = 1;
	return 0;
}

static int h_fwd_static(void);

static inline int unused_fwd_static(void)
{
	return (int)sizeof(typeof(typeof(&h_fwd_static)));
}

static inline int h_fwd_static(void)
{
	return 12;
}

static inline int h_blk(void)
{
	return 11;
}

static inline int unused_blk(void)
{
	extern int h_blk(void);
	return (int)sizeof(typeof(typeof(&h_blk)));
}

int main_fn(void)
{
	return 0;
}

/*
 * check-name: typeof-nested-inline-redecl
 * check-command: test-linearize -std=gnu11 -Wno-decl $file
 *
 * check-output-ignore
 * check-output-contains: ^main_fn:
 * check-output-excludes: ^h_gnu:
 * check-output-excludes: ^h_static:
 * check-output-excludes: ^h_fwd_gnu:
 * check-output-excludes: ^h_fwd_static:
 * check-output-excludes: ^h_blk:
 */
