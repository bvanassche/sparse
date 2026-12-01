struct __attribute__((capability("mutex"))) Mutex { int x; };
struct Mutex mu1, mu2;
int data __attribute__((guarded_by(mu1)));
int data2 __attribute__((guarded_by(mu2)));
int g_r;

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
void unlock_sh(struct Mutex *m) __attribute__((release_shared_capability(m)));
int trylock(struct Mutex *m) __attribute__((try_acquire_capability(1, m)));
int range_trylock_zero(void) __attribute__((try_acquire_capability_range(0, 0, mu1)));
void *try_ptr(struct Mutex *m)
	__attribute__((try_acquire_capability_range(1, 0xffffffffffffffffULL, m)));
int opaque_id(int x);

/* ========================================================================
 * C14: Self-assignment in trylock conditions
 * ======================================================================== */

void c14_self_neg_bad(void)
{
	int r = trylock(&mu1);
	if ((r = !r)) {
		data = 1;
		unlock(&mu1);
	}
}

void c14_self_neg_good(void)
{
	int r = trylock(&mu1);
	if ((r = !r))
		return;
	data = 1;
	unlock(&mu1);
}

void c14_copy_self_neg_bad(void)
{
	int r = trylock(&mu1);
	int b = (r = !r);
	if (b) {
		data = 1;
		unlock(&mu1);
	}
}

void c14_copy_self_neg_good(void)
{
	int r = trylock(&mu1);
	int b = (r = !r);
	if (b)
		return;
	data = 1;
	unlock(&mu1);
}

void c14_self_eq_zero_bad(void)
{
	int r = trylock(&mu1);
	if ((r = (r == 0))) {
		data = 1;
		unlock(&mu1);
	}
}

void c14_self_eq_zero_good(void)
{
	int r = trylock(&mu1);
	if ((r = (r == 0)))
		return;
	data = 1;
	unlock(&mu1);
}

void c14_nested_self_neg_good(void)
{
	int r = trylock(&mu1);
	if ((r = (r = !r)))
		return;
	data = 1;
	unlock(&mu1);
}

void c14_self_id_good(void)
{
	int r = trylock(&mu1);
	if ((r = r)) {
		data = 1;
		unlock(&mu1);
	}
}

void c14_cmp_self_neg_good(void)
{
	int r = trylock(&mu1);
	if ((r = !r) == 0) {
		data = 1;
		unlock(&mu1);
	}
}

void c14_cmp_self_neg_bad(void)
{
	int r = trylock(&mu1);
	if ((r = !r) == 1) {
		data = 1;
		unlock(&mu1);
	}
}

void c14_nonlocal_and_volatile_good(void)
{
	volatile int vr;
	if ((g_r = trylock(&mu1))) {
		data = 1;
		unlock(&mu1);
	}
	if ((vr = trylock(&mu1))) {
		data = 1;
		unlock(&mu1);
	}
}

int c14_callee_bad(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if ((r = !r))
		return 1;
	unlock(&mu1);
	return 0;
}

int c14_callee_good(void) __attribute__((try_acquire_capability(1, mu1)))
{
	int r = trylock(&mu1);
	if ((r = !r))
		return 0;
	return 1;
}

/* ========================================================================
 * C15: Overlapping sibling trylock attributes for the same capability
 * ======================================================================== */

int multi_cap_attr_trylock(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1, mu2)))
	__attribute__((try_acquire_capability_range(2, 2, mu1)));

int mixed_mode_trylock(void)
	__attribute__((try_acquire_capability_range(1, 1, mu1)))
	__attribute__((try_acquire_shared_capability_range(2, 2, mu1)));

void c15_silent_leak_r2(void)
{
	int r = multi_cap_attr_trylock();
	if (r == 1) {
		data = 1;
		data2 = 1;
		unlock(&mu2);
		unlock(&mu1);
	} else if (r == 2) {
		data = 2;
	} else {
		return;
	}
	if (r == 0)
		return;
}

void c15_silent_leak_r1(void)
{
	int r = multi_cap_attr_trylock();
	if (r == 1) {
		data = 1;
		data2 = 1;
		unlock(&mu2);
	} else if (r == 2) {
		data = 2;
		unlock(&mu1);
	} else {
		return;
	}
	if (r == 0)
		return;
}

void c15_valid_unlock_r2(void)
{
	int r = multi_cap_attr_trylock();
	if (r == 1) {
		data = 1;
		data2 = 1;
		unlock(&mu2);
		unlock(&mu1);
	} else if (r == 2) {
		data = 2;
	} else {
		return;
	}
	if (r == 2)
		unlock(&mu1);
}

void c15_valid_unlock_r1(void)
{
	int r = multi_cap_attr_trylock();
	if (r == 1) {
		data = 1;
		data2 = 1;
		unlock(&mu2);
	} else if (r == 2) {
		data = 2;
		unlock(&mu1);
	} else {
		return;
	}
	if (r == 1)
		unlock(&mu1);
}

void c15_valid_switch_r1(void)
{
	int r = multi_cap_attr_trylock();
	if (r == 1) {
		unlock(&mu2);
	} else if (r == 2) {
		unlock(&mu1);
	} else {
		return;
	}
	switch (r) {
	case 1:
		unlock(&mu1);
		break;
	default:
		break;
	}
}

void c15_mixed_mode_valid(void)
{
	int r = mixed_mode_trylock();
	if (r == 1) {
		data = 1;
		unlock(&mu1);
	} else if (r == 2) {
		(void)data;
	} else {
		return;
	}
	if (r == 2)
		unlock_sh(&mu1);
}

void c15_mixed_mode_leak(void)
{
	int r = mixed_mode_trylock();
	if (r == 1) {
		data = 1;
		unlock(&mu1);
	} else if (r == 2) {
		(void)data;
	} else {
		return;
	}
	if (r == 0)
		return;
}

/* ========================================================================
 * C16: Prototyped inline helpers (K&R definitions tested in -kr.c)
 * ======================================================================== */

static inline int proto_is_zero_int(int x) { return x == 0; }
static inline int proto_is_zero_uc(unsigned char x) { return x == 0; }

void c16_proto_good(void)
{
	int r = range_trylock_zero();
	if (proto_is_zero_int(r)) {
		data = 1;
		unlock(&mu1);
	}
}

void c16_proto_uc_bad(void)
{
	int r = range_trylock_zero();
	if (proto_is_zero_uc(r)) {
		data = 1;
		unlock(&mu1);
	}
}

/* ========================================================================
 * C17: Deep logical chains and depth-exceeded fail-closed scanning
 * ======================================================================== */

#define OR4(x) x || x || x || x
#define OR16(x) OR4(x) || OR4(x) || OR4(x) || OR4(x)
#define OR64(x) OR16(x) || OR16(x) || OR16(x) || OR16(x)
#define OR528(x) OR64(x) || OR64(x) || OR64(x) || OR64(x) || \
		 OR64(x) || OR64(x) || OR64(x) || OR64(x) || OR16(x)

#define AND4(x) x && x && x && x
#define AND16(x) AND4(x) && AND4(x) && AND4(x) && AND4(x)
#define AND64(x) AND16(x) && AND16(x) && AND16(x) && AND16(x)
#define AND528(x) AND64(x) && AND64(x) && AND64(x) && AND64(x) && \
		  AND64(x) && AND64(x) && AND64(x) && AND64(x) && AND16(x)

#define NOT4(x) !!!!(x)
#define NOT16(x) NOT4(NOT4(NOT4(NOT4(x))))
#define NOT64(x) NOT16(NOT16(NOT16(NOT16(x))))
#define NOT528(x) NOT64(NOT64(NOT64(NOT64(NOT64(NOT64(NOT64(NOT64(NOT16(x)))))))))

#define CALL4(x) opaque_id(opaque_id(opaque_id(opaque_id(x))))
#define CALL16(x) CALL4(CALL4(CALL4(CALL4(x))))
#define CALL64(x) CALL16(CALL16(CALL16(CALL16(x))))
#define CALL528(x) CALL64(CALL64(CALL64(CALL64(CALL64(CALL64(CALL64(CALL64(CALL16(x)))))))))

void c17_or_chain_escape_bad(int c)
{
	int r = trylock(&mu1);
	int *p = nullptr;
	if (((p = &r, 0) || OR528(c)))
		return;
	*p = 1;
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

void c17_and_chain_escape_bad(int c)
{
	int r = trylock(&mu1);
	int *p = nullptr;
	if (((p = &r, 1) && AND528(c)))
		return;
	*p = 1;
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

void c17_or_chain_no_escape_good(int c)
{
	int r = trylock(&mu1);
	if ((0 || OR528(c)))
		return;
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

void c17_unary_chain_escape_bad(void)
{
	int r = trylock(&mu1);
	int *p = nullptr;
	if (NOT528((p = &r, 0)))
		return;
	*p = 1;
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

void c17_depth_exceeded_escape_bad(void)
{
	int r = trylock(&mu1);
	int *p = nullptr;
	if (CALL528((p = &r, 0)))
		return;
	*p = 1;
	if (r) {
		data = 1;
		unlock(&mu1);
	}
}

void c17_depth_exceeded_comma_mod_bad(void)
{
	int r = trylock(&mu1);
	if ((CALL528((r = 1)), r)) {
		data = 1;
		unlock(&mu1);
	}
}

/* ========================================================================
 * E25: C23 nullptr evaluation in pure expression ranges
 * ======================================================================== */

void e25_eq_nullptr_good(void)
{
	void *p = try_ptr(&mu1);
	if (p == nullptr)
		return;
	data = 1;
	unlock(&mu1);
}

void e25_ne_nullptr_good(void)
{
	void *p = try_ptr(&mu1);
	if (nullptr != p) {
		data = 1;
		unlock(&mu1);
	}
}

void e25_cast_nullptr_good(void)
{
	void *p = try_ptr(&mu1);
	if (p == (void *)nullptr)
		return;
	data = 1;
	unlock(&mu1);
}

void e25_cast_zero_nullptr_t_good(void)
{
	void *p = try_ptr(&mu1);
	if (p == (void *)(typeof(nullptr))0)
		return;
	data = 1;
	unlock(&mu1);
}

void e25_nullptr_var_good(void)
{
	typeof(nullptr) np = nullptr;
	void *p = try_ptr(&mu1);
	if (p == np)
		return;
	data = 1;
	unlock(&mu1);
}

void e25_ptr_init_nullptr_good(void)
{
	void *q = nullptr;
	void *p = try_ptr(&mu1);
	if (p == q)
		return;
	data = 1;
	unlock(&mu1);
}

void e25_eq_nullptr_bad(void)
{
	void *p = try_ptr(&mu1);
	if (p == nullptr) {
		data = 1;
		unlock(&mu1);
	}
}

void *e25_callee_return_nullptr_good(int c)
	__attribute__((try_acquire_capability_range(1, 0xffffffffffffffffULL, mu1)))
{
	if (!c)
		return nullptr;
	lock(&mu1);
	return &mu1;
}

void *e25_callee_return_nullptr_leak(int c)
	__attribute__((try_acquire_capability_range(1, 0xffffffffffffffffULL, mu1)))
{
	if (!c) {
		lock(&mu1);
		return nullptr;
	}
	return nullptr;
}

int e25_callee_cmp_nullptr_good(void) __attribute__((try_acquire_capability(1, mu1)))
{
	if (try_ptr(&mu1) == nullptr)
		return 0;
	return 1;
}

/* ========================================================================
 * C10 / C11 / C12: Compound-literal escape, PTR_ERR logical chains, weak after inline
 * ======================================================================== */

extern int take_ip(int *p);

void c10_compound_lit_escape(void)
{
	int r = trylock(&mu1);
	(void)(int [1]){ (take_ip(&r), 0) };
	if (r)
		unlock(&mu1);
}

void c11_compound_or_good(void)
{
	int r = range_trylock_zero();
	if (r < 0 || r > 0)
		return;
	unlock(&mu1);
}

void c11_compound_and_good(void)
{
	int r = range_trylock_zero();
	if (r >= 0 && r <= 0)
		unlock(&mu1);
}

void c11_prior_if_and_good(int c)
{
	int r = range_trylock_zero();
	if (r < 0)
		return;
	if (c && r <= 0)
		unlock(&mu1);
	else if (r == 0)
		unlock(&mu1);
}

static inline int c12_weak_wrap(struct Mutex *m)
{
	return trylock(m);
}
int c12_weak_wrap(struct Mutex *m) __attribute__((weak));

void c12_weak_after_inline(void)
{
	if (c12_weak_wrap(&mu1))
		unlock(&mu1);
}

/*
 * check-name: thread-safety-value-fixes
 * check-command: sparse -std=gnu23 -Wno-decl -Wthread-safety -Wthread-safety-beta $file
 *
 * check-error-start
thread-safety-value-fixes.c:24:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:25:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:27:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:22:24: note: mutex acquired here
thread-safety-value-fixes.c:43:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:44:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:46:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:40:24: note: mutex acquired here
thread-safety-value-fixes.c:62:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:63:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:65:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:60:24: note: mutex acquired here
thread-safety-value-fixes.c:107:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:108:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:110:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:105:24: note: mutex acquired here
thread-safety-value-fixes.c:129:17: warning: expecting mutex 'mu1' to be held at the end of function
thread-safety-value-fixes.c:125:41: note: mutex acquired here
thread-safety-value-fixes.c:167:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:156:39: note: mutex acquired here
thread-safety-value-fixes.c:169:1: warning: mutex 'mu1' is still held at the end of function
thread-safety-value-fixes.c:156:39: note: mutex acquired here
thread-safety-value-fixes.c:184:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:173:39: note: mutex acquired here
thread-safety-value-fixes.c:186:1: warning: mutex 'mu1' is still held at the end of function
thread-safety-value-fixes.c:173:39: note: mutex acquired here
thread-safety-value-fixes.c:267:13: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:258:35: note: mutex acquired here
thread-safety-value-fixes.c:291:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:292:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:330:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:331:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:343:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:344:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:367:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:368:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:380:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:381:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:389:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:390:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:458:17: warning: writing variable 'data' requires holding mutex 'mu1' exclusively
thread-safety-value-fixes.c:459:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:461:1: warning: mutex 'mu1' is not held on every path through here
thread-safety-value-fixes.c:456:26: note: mutex acquired here
thread-safety-value-fixes.c:477:17: warning: mutex 'mu1' is still held at the end of function
thread-safety-value-fixes.c:476:21: note: mutex acquired here
thread-safety-value-fixes.c:500:23: warning: releasing mutex 'mu1' that was not held
thread-safety-value-fixes.c:538:23: warning: releasing mutex 'mu1' that was not held
 * check-error-end
 */
