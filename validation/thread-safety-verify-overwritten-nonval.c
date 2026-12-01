typedef struct __attribute__((capability("mutex"))) mutex {
	int x;
} mutex_t;

extern mutex_t mu1, mu2;
extern int arr[2];
extern int cond;
int try_lock(mutex_t *m) __attribute__((try_acquire_capability(1, m)));

static int test_stmt_expr_nonval(void) __attribute__((try_acquire_capability(1, &mu2)))
{
	int r2 = ({
		int t = try_lock(&mu1);
		try_lock(&mu2);
	});
	if (cond)
		return r2;
	return r2;
}

static int test_comma_lhs(void) __attribute__((try_acquire_capability(1, &mu2)))
{
	int r1;
	int r2 = ((r1 = try_lock(&mu1)), try_lock(&mu2));
	r1 = 0;
	(void)r1;
	return r2;
}

static int test_assign_lhs(void) __attribute__((try_acquire_capability(1, &mu2)))
{
	int r1;
	int r2 = (arr[(r1 = try_lock(&mu1)) & 1] = try_lock(&mu2));
	r1 = 0;
	(void)r1;
	return r2;
}

static int test_expect_arg2(void) __attribute__((try_acquire_capability(1, &mu2)))
{
	int r1;
	int r2 = __builtin_expect(try_lock(&mu2), (r1 = try_lock(&mu1)));
	r1 = 0;
	(void)r1;
	return r2;
}

/*
 * check-name: thread-safety-verify-overwritten-nonval
 * check-command: sparse -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-verify-overwritten-nonval.c:17:17: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-overwritten-nonval.c:13:33: note: mutex acquired here
thread-safety-verify-overwritten-nonval.c:18:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-overwritten-nonval.c:13:33: note: mutex acquired here
thread-safety-verify-overwritten-nonval.c:27:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-overwritten-nonval.c:24:33: note: mutex acquired here
thread-safety-verify-overwritten-nonval.c:36:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-overwritten-nonval.c:33:37: note: mutex acquired here
thread-safety-verify-overwritten-nonval.c:45:9: warning: mutex 'mu1' is still held at the end of function
thread-safety-verify-overwritten-nonval.c:42:65: note: mutex acquired here
 * check-error-end
 */
