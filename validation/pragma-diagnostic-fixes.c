/* Regression tests for E30, E31, and E32 diagnostic pragma fixes. */

extern void do_work(void);
extern void ctx_lock(void) __attribute__((context(0, 1)));
extern void ctx_unlock(void) __attribute__((context(1, 0)));

/*
 * E30: Balanced unlock+relock inside -Wcontext ignored regions and under
 * -Wno-context before a pragma-enabled return must not leave a bogus +1 count.
 */
static int e30_wno_context_balanced(int c)
{
	ctx_unlock();
	if (c)
		do_work();
	ctx_lock();
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
	return 0;
#pragma GCC diagnostic pop
}

static int e30_wno_context_extra_lock(void)
{
	ctx_unlock();
	do_work();
	ctx_lock();
	ctx_lock();
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
	return 0;
#pragma GCC diagnostic pop
}

#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"

static void e30_ignored_balanced(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock();
	do_work();
	ctx_lock();
#pragma GCC diagnostic pop
}

static void e30_ignored_balanced_branches(int c)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock();
	if (c)
		do_work();
	else
		do_work();
	ctx_lock();
#pragma GCC diagnostic pop
}

static void e30_held_drop_two_relock_two(void) __attribute__((context(0, 1, 1)))
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock();
	ctx_unlock();
	do_work();
	ctx_lock();
	ctx_lock();
#pragma GCC diagnostic pop
}

static void e30_leak_after_ignored_unlock(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock();
#pragma GCC diagnostic pop
	ctx_lock();
}

static void e30_leak_after_ignored_balanced(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock();
	ctx_lock();
#pragma GCC diagnostic pop
	ctx_lock();
}

static void e30_unexpected_unlock_after_ignored_unlock(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock();
#pragma GCC diagnostic pop
	ctx_unlock();
}

#pragma GCC diagnostic pop

/*
 * E31: Function-scoped #pragma clang diagnostic warning "-Wthread-safety-analysis"
 * must not leak -Wthread-safety-pointer/precise/negative into sibling functions.
 */
struct __attribute__((capability("mutex"))) e31_mutex { int v; };
static struct e31_mutex e31_m1, e31_m2;
static void e31_lock(struct e31_mutex *m) __attribute__((acquire_capability(m)));
static void e31_unlock(struct e31_mutex *m) __attribute__((release_capability(m)));
static void e31_take_ptr(int *p) { (void)p; }

struct e31_box {
	struct e31_mutex mu;
	int val __attribute__((guarded_by(mu)));
};

static int e31_guarded __attribute__((guarded_by(e31_m1)));

static void e31_sibling_before(struct e31_box *b1, struct e31_box *b2)
{
	e31_take_ptr(&e31_guarded);
	e31_lock(&e31_m2);
	e31_guarded = 1;
	e31_unlock(&e31_m2);
	e31_lock(&b2->mu);
	b1->val = 1;
	e31_unlock(&b2->mu);
}

static void e31_enabled_fn(struct e31_box *b1, struct e31_box *b2)
{
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety-analysis"
	e31_take_ptr(&e31_guarded);
	e31_lock(&e31_m2);
	e31_guarded = 2;
	e31_unlock(&e31_m2);
	e31_lock(&b2->mu);
	b1->val = 2;
	e31_unlock(&b2->mu);
#pragma clang diagnostic pop
}

static void e31_sibling_after(struct e31_box *b1, struct e31_box *b2)
{
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety-pointer"
#pragma clang diagnostic warning "-Wthread-safety-precise"
#pragma clang diagnostic warning "-Wthread-safety-negative"
	e31_take_ptr(&e31_guarded);
	e31_lock(&e31_m2);
	e31_guarded = 3;
	e31_unlock(&e31_m2);
	e31_lock(&b2->mu);
	b1->val = 3;
	e31_unlock(&b2->mu);
#pragma clang diagnostic pop
}

static int e31_enabled_in_nested_decl(int c)
{
	if (c) {
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety-analysis"
		int x = e31_guarded;
#pragma clang diagnostic pop
		return x;
	}
	return 0;
}

static void e31_enabled_at_endpos(void) __attribute__((requires_capability(!e31_m1)))
{
	e31_lock(&e31_m1);
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety-analysis"
}
#pragma clang diagnostic pop

/*
 * E32: Diagnostic pragma option strings decode standard C escape sequences
 * per string literal token while rejecting invalid escapes and NUL bytes.
 */
static int e32_var;

static int e32_valid_escapes(void)
{
	int sum = 0;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\x2dWshadow"
	{ int e32_var = 1; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\x0002dWshadow"
	{ int e32_var = 2; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\055Wshadow"
	{ int e32_var = 3; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsh" "\x61" "dow"
	{ int e32_var = 4; sum += e32_var; }
#pragma GCC diagnostic pop

	_Pragma("GCC diagnostic push")
	_Pragma("GCC diagnostic ignored \"\\x2dWshadow\"")
	{ int e32_var = 7; sum += e32_var; }
	_Pragma("GCC diagnostic pop")

	_Pragma("GCC diagnostic push")
	_Pragma("GCC diagnostic ignored \"\\055Wshadow\"")
	{ int e32_var = 8; sum += e32_var; }
	_Pragma("GCC diagnostic pop")

	_Pragma("GCC diagnostic push")
	_Pragma("GCC diagnostic ignored \"-Wsh\" \"\\x61\" \"dow\"")
	{ int e32_var = 9; sum += e32_var; }
	_Pragma("GCC diagnostic pop")

	return sum;
}

static int e32_rejected_escapes(void)
{
	int sum = 0;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow\x00"
	{ int e32_var = 1; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wshadow\0"
	{ int e32_var = 2; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\x00-Wshadow"
	{ int e32_var = 3; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\0-Wshadow"
	{ int e32_var = 4; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\x12dWshadow"
	{ int e32_var = 5; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\455Wshadow"
	{ int e32_var = 6; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsh\adow"
	{ int e32_var = 7; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsha\qdow"
	{ int e32_var = 8; sum += e32_var; }
#pragma GCC diagnostic pop

	_Pragma("GCC diagnostic push")
	_Pragma("GCC diagnostic ignored \"-Wshadow\\x00\"")
	{ int e32_var = 9; sum += e32_var; }
	_Pragma("GCC diagnostic pop")

	_Pragma("GCC diagnostic push")
	_Pragma("GCC diagnostic ignored \"-Wshadow\\0\"")
	{ int e32_var = 10; sum += e32_var; }
	_Pragma("GCC diagnostic pop")

	_Pragma("GCC diagnostic push")
	_Pragma("GCC diagnostic ignored \"-Wsha\\qdow\"")
	{ int e32_var = 11; sum += e32_var; }
	_Pragma("GCC diagnostic pop")

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\u0000-Wshadow"
	{ int e32_var = 12; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\ud800-Wshadow"
	{ int e32_var = 13; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\U00110000-Wshadow"
	{ int e32_var = 14; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\u002dWshadow"
	{ int e32_var = 15; sum += e32_var; }
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "\U0000002dWshadow"
	{ int e32_var = 16; sum += e32_var; }
#pragma GCC diagnostic pop

	return sum;
}

/* C3: inlined unlock / __context__ inside #pragma GCC diagnostic ignored "-Wcontext" */
static inline void c3_wrap_unlock(void) __attribute__((context(1, 0)))
{
	ctx_unlock();
}

static inline void c3_wrap_ctx(void)
{
	__context__(-1);
}

#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"

static void c3_inlined_ignored(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	c3_wrap_unlock();
	c3_wrap_ctx();
#pragma GCC diagnostic pop
}

/* C4: -Wcontext branch-order symmetry with ignored underflow */
static int c4_g1(int c)
{
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
		ctx_unlock();
#pragma GCC diagnostic pop
	} else {
		ctx_lock();
	}
	return 0;
}

static int c4_g2(int c)
{
	if (!c) {
		ctx_lock();
	} else {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
		ctx_unlock();
#pragma GCC diagnostic pop
	}
	return 0;
}

#pragma GCC diagnostic pop

/* C5: deep Elvis DAG must not blow up pragma scanning */
static int c5_elvis_dag(int x)
{
	return ((((((((((((((((((((((((((((x ?: 1) ?: 1) ?: 1) ?: 1) ?: 1)
		?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1)
		?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1) ?: 1)
		?: 1) ?: 1) ?: 1);
}

/*
 * check-name: pragma-diagnostic-fixes
 * check-command: sparse -Wno-decl -Wshadow -Wno-context -Wthread-safety-pointer -Wthread-safety-precise -Wthread-safety-negative $file
 *
 * check-error-start
pragma-diagnostic-fixes.c:235:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:240:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:245:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:250:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:255:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:260:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:265:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:270:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:275:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:280:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:285:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:290:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:295:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:300:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:305:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:310:15: warning: symbol 'e32_var' shadows an earlier one
pragma-diagnostic-fixes.c:185:12: originally declared here
pragma-diagnostic-fixes.c:135:23: warning: passing pointer to variable 'e31_guarded' requires holding mutex 'e31_m1'
pragma-diagnostic-fixes.c:136:17: warning: acquiring mutex 'e31_m2' requires negative capability '!e31_m2'
pragma-diagnostic-fixes.c:137:9: warning: writing variable 'e31_guarded' requires holding mutex 'e31_m1' exclusively
pragma-diagnostic-fixes.c:140:11: warning: writing variable 'val' requires holding mutex 'b1->mu' exclusively
pragma-diagnostic-fixes.c:140:11: note: found near match 'b2->mu'
pragma-diagnostic-fixes.c:166:25: warning: reading variable 'e31_guarded' requires holding mutex 'e31_m1'
pragma-diagnostic-fixes.c:178:1: warning: mutex 'e31_m1' is still held at the end of function
pragma-diagnostic-fixes.c:175:17: note: mutex acquired here
pragma-diagnostic-fixes.c:23:12: warning: context imbalance in 'e30_wno_context_extra_lock' - wrong count at exit
pragma-diagnostic-fixes.c:73:13: warning: context imbalance in 'e30_leak_after_ignored_unlock' - wrong count at exit
pragma-diagnostic-fixes.c:82:13: warning: context imbalance in 'e30_leak_after_ignored_balanced' - wrong count at exit
pragma-diagnostic-fixes.c:92:13: warning: context imbalance in 'e30_unexpected_unlock_after_ignored_unlock' - unexpected unlock
pragma-diagnostic-fixes.c:350:9: warning: context imbalance in 'c4_g1' - different lock contexts for basic block
pragma-diagnostic-fixes.c:363:9: warning: context imbalance in 'c4_g2' - different lock contexts for basic block
 * check-error-end
 */
