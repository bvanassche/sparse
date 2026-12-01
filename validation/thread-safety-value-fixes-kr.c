/*
 * C16: K&R inline helper parameter conversion soundness (requires GNU11, not C23).
 */
struct __attribute__((capability("mutex"))) Mutex { int x; };
struct Mutex mu1;
int data __attribute__((guarded_by(mu1)));

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
int range_trylock_zero(void) __attribute__((try_acquire_capability_range(0, 0, mu1)));
int range_trylock_one(void) __attribute__((try_acquire_capability_range(1, 1, mu1)));

static inline int kr_is_zero_uc(x)
	unsigned char x;
{
	return x == 0;
}

static inline int kr_id_uc(x)
	unsigned char x;
{
	return x;
}

static inline int kr_id_bool(x)
	_Bool x;
{
	return x;
}

void c16_kr_cond_bad(void)
{
	int r = range_trylock_zero();
	if (kr_is_zero_uc(r)) {
		data = 1;
		unlock(&mu1);
	}
}

void c16_kr_identity_uc_bad(void)
{
	int r = range_trylock_zero();
	if (!kr_id_uc(r)) {
		data = 1;
		unlock(&mu1);
	}
}

void c16_kr_identity_bool_bad(void)
{
	int r = range_trylock_one();
	if (kr_id_bool(r)) {
		data = 1;
		unlock(&mu1);
	}
}

void c16_kr_cmp_identity_bad(void)
{
	int r = range_trylock_zero();
	if (kr_id_uc(r) == 0) {
		data = 1;
		unlock(&mu1);
	}
}

int c16_kr_callee_eval_bad(void) __attribute__((try_acquire_capability_range(1, 1, mu1)))
{
	int x = 256;
	if (kr_is_zero_uc(x))
		return 1;
	lock(&mu1);
	return 1;
}

int c16_kr_callee_constrain_leaf_bad(int x)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
{
	if (x == 256 && kr_is_zero_uc(x))
		return 1;
	lock(&mu1);
	return 1;
}

int c16_kr_callee_constrain_cmp_bad(int x)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
{
	if (x == 256 && kr_id_uc(x) == 0)
		return 1;
	lock(&mu1);
	return 1;
}

static inline int proto_is_zero_int(int x)
{
	return x == 0;
}

static inline int proto_id_int(int x)
{
	return x;
}

void c16_proto_good(void)
{
	int r = range_trylock_zero();
	if (proto_is_zero_int(r)) {
		data = 1;
		unlock(&mu1);
	}
	int r2 = range_trylock_one();
	if (proto_id_int(r2) == 1) {
		data = 2;
		unlock(&mu1);
	}
}

/*
 * check-name: thread-safety-value-fixes-kr
 * check-command: sparse -std=gnu11 -Wno-decl -Wno-old-style-definition -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-value-fixes-kr.c:35:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes-kr.c:36:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes-kr.c:44:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes-kr.c:45:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes-kr.c:53:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes-kr.c:54:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes-kr.c:62:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes-kr.c:63:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes-kr.c:71:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-value-fixes-kr.c:67:49: note: mutex acquired here
thread-safety-value-fixes-kr.c:80:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-value-fixes-kr.c:77:24: note: mutex acquired here
thread-safety-value-fixes-kr.c:89:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-value-fixes-kr.c:86:24: note: mutex acquired here
 * check-error-end
 */
