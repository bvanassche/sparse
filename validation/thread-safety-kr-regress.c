/*
 * K&R function parameter & attribute handling (requires C11/GNU11, not C23).
 */
struct __attribute__((capability("mutex"))) Mutex {};
struct Mutex mu1;
void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));

static void kr_fn(struct Mutex *m) __attribute__((requires_capability(m)));
static void kr_fn(m)
	struct Mutex *m;
{
	(void)m;
}

static void kr_param_fnptr(m, cb)
	struct Mutex *m;
	void (*cb)(void) __attribute__((acquire_capability(m)));
{
	cb();
	unlock(m);
}

static void kr_param_fnptr_leak(m, cb)
	struct Mutex *m;
	void (*cb)(void) __attribute__((acquire_capability(m)));
{
	cb();
}

static int kr_pos_fn(fp)
	void (*const fp)(void) __attribute__((pass_object_size(0)));
{
	return fp != (void *)0;
}

static void test_kr_call(void)
{
	kr_fn(&mu1);
	lock(&mu1);
	kr_fn(&mu1);
	unlock(&mu1);
	kr_param_fnptr(&mu1, (void (*)(void))0);
	kr_param_fnptr_leak(&mu1, (void (*)(void))0);
	(void)kr_pos_fn((void (*)(void))0);
}

/*
 * check-name: thread-safety-kr-regress
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition -Wthread-safety $file
 *
 * check-error-start
thread-safety-kr-regress.c:29:1: warning: mutex 'm' is still held at the end of function
thread-safety-kr-regress.c:28:11: note: mutex acquired here
thread-safety-kr-regress.c:39:14: warning: calling function 'kr_fn' requires holding mutex 'mu1' exclusively
 * check-error-end
 */
