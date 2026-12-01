/*
 * Regression tests for C8 (overloaded calls inside thread-safety attributes on
 * sibling overloads) and E12 (block-scope extern redeclarations linking to
 * visible file-scope static declarations per C11 6.2.2p4).
 */
#define OV __attribute__((overloadable))

struct __attribute__((capability("mutex"))) Mutex { int x; };
static struct Mutex mu;
static void ts_lock(struct Mutex *m) __attribute__((acquire_capability(m)));
static void ts_unlock(struct Mutex *m) __attribute__((release_capability(m)));

/* C8 */
extern struct Mutex *c8_get_mu(int x) OV;
extern struct Mutex *c8_get_mu(struct Mutex *m)
	__attribute__((overloadable, lock_returned(c8_get_mu(1))));
extern struct Mutex *c8_get_mu2(int x) OV,
	*c8_get_mu2(struct Mutex *m)
	__attribute__((overloadable, lock_returned(c8_get_mu2(1))));
extern struct Mutex *c8_get_mu3(int x) OV;
extern struct Mutex *c8_get_mu3(struct Mutex *m)
	__attribute__((lock_returned(c8_get_mu3(1))));

static void test_c8_ok(struct Mutex *m)
{
	ts_lock(c8_get_mu(m));
	ts_unlock(c8_get_mu(1));
	ts_lock(c8_get_mu2(m));
	ts_unlock(c8_get_mu2(1));
	ts_lock(c8_get_mu3(m));
	ts_unlock(c8_get_mu3(1));
}

static void test_c8_leak(struct Mutex *m)
{
	ts_lock(c8_get_mu(m));
}

/* E12 */
static void e12_sfn(void) __attribute__((requires_capability(mu)));
static int e12_svar __attribute__((guarded_by(mu)));
static void e12_sov(int x) __attribute__((overloadable, requires_capability(mu)));
static void e12_sov(double x) OV;
static int e12_shadowed __attribute__((guarded_by(mu)));

static void test_e12(void)
{
	{
		extern void e12_sfn(void);
		extern int e12_svar;
		extern void e12_sov(int x) OV;
		e12_sfn();
		e12_svar = 1;
		e12_sov(1);
	}
	{
		int e12_shadowed = 0;
		(void)e12_shadowed;
		{
			extern int e12_shadowed;
			e12_shadowed = 1;
		}
	}
}

/*
 * check-name: thread-safety-overloadable-extern
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-overloadable-extern.c:37:1: warning: mutex 'c8_get_mu(1)' is still held at the end of function
thread-safety-overloadable-extern.c:36:16: note: mutex acquired here
thread-safety-overloadable-extern.c:52:24: warning: calling function 'e12_sfn' requires holding mutex 'mu' exclusively
thread-safety-overloadable-extern.c:53:17: warning: writing variable 'e12_svar' requires holding mutex 'mu' exclusively
thread-safety-overloadable-extern.c:54:24: warning: calling function 'e12_sov' requires holding mutex 'mu' exclusively
 * check-error-end
 */
