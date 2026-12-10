/*
 * Replaying a preamble inline wrapper in a later translation unit must
 * evaluate, expand, and linearize TU2-defined inline callees across both 1-hop
 * and 2-hop chains (including preamble-defined intermediates) without
 * duplicating diagnostics.
 */
static inline int leaf1(void)
{
	return (1 << 40) + (1 / 0);
}

static inline int leaf2(void)
{
	int *p = 1;
	return (int)(long)p + (1 << 40) + (1 / 0);
}

static inline int mid2(void)
{
	return leaf2();
}

static inline int leaf3(void)
{
	int *q = 1;
	return (int)(long)q + (1 << 40) + (1 / 0);
}

static int (*tu2_p1)(void) = &wrapper1;
static int (*tu2_p2)(void) = &wrapper2;
static int (*tu2_p3)(void) = &wrapper3;

/*
 * check-name: inline-replay-tu-callee-diag
 * check-command: sparse -Wno-decl -include inline-replay-tu-callee-diag.inc inline-replay-tu-callee-diag-tu1.inc $file
 *
 * check-error-start
inline-replay-tu-callee-diag.c:9:31: warning: division by zero
inline-replay-tu-callee-diag.c:9:22: warning: shift too big (40) for type int
inline-replay-tu-callee-diag.c:14:18: warning: incorrect type in initializer (different base types)
inline-replay-tu-callee-diag.c:14:18:    expected int *p
inline-replay-tu-callee-diag.c:14:18:    got int
inline-replay-tu-callee-diag.c:15:46: warning: division by zero
inline-replay-tu-callee-diag.c:15:37: warning: shift too big (40) for type int
inline-replay-tu-callee-diag.c:25:18: warning: incorrect type in initializer (different base types)
inline-replay-tu-callee-diag.c:25:18:    expected int *q
inline-replay-tu-callee-diag.c:25:18:    got int
inline-replay-tu-callee-diag.c:26:46: warning: division by zero
inline-replay-tu-callee-diag.c:26:37: warning: shift too big (40) for type int
 * check-error-end
 */
