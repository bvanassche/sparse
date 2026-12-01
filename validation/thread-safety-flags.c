struct __attribute__((capability("mutex"))) Mutex { int x; };
struct S {
	struct Mutex mu;
	int val __attribute__((guarded_by(mu)));
};

struct Mutex gmu;
void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));
void req_neg(void) __attribute__((requires_capability(!gmu)));

void test_negative_missing(void)
{
	lock(&gmu);
	unlock(&gmu);
}

void test_negative_call_missing(void)
{
	req_neg();
}

void test_negative_ok(void) __attribute__((requires_capability(!gmu)))
{
	lock(&gmu);
	unlock(&gmu);
	req_neg();
}

void test_precise_and_verbose(struct S *a, struct S *b)
{
	lock(&a->mu);
	b->val = 1;
	unlock(&a->mu);
}

/* Repeated redeclarations must not duplicate; distinct release kinds both apply (matching Clang) */
extern int rep_x __attribute__((guarded_by(gmu)));
int rep_x __attribute__((guarded_by(gmu)));

void rep_req(struct Mutex *m) __attribute__((requires_capability(m)));
void rep_req(struct Mutex *p) __attribute__((requires_capability(p))) {}

void conf_rel(struct Mutex *m) __attribute__((release_generic_capability(m)));
void conf_rel(struct Mutex *p) __attribute__((release_capability(p)))
	__attribute__((no_thread_safety_analysis)) {}

void test_redecl_dedup(void) __attribute__((requires_capability(!gmu)))
{
	rep_x = 1;
	rep_req(&gmu);
	lock(&gmu);
	conf_rel(&gmu);
}

/* Runtime __builtin_constant_p("hello") folds to 1; comma side effect does not */
int side_effect(void);
void test_runtime_bcp(void)
{
	if (!__builtin_constant_p("hello"))
		rep_x = 2;
	if (!__builtin_constant_p((side_effect(), 1)))
		rep_x = 3;
}

/*
 * check-name: thread-safety negative and verbose flags
 * check-command: sparse -Wno-decl -Wthread-safety -Wthread-safety-negative -Wthread-safety-verbose $file
 *
 * check-error-start
thread-safety-flags.c:14:13: warning: acquiring mutex 'gmu' requires negative capability '!gmu'
thread-safety-flags.c:12:6: note: thread warning in function 'test_negative_missing'
thread-safety-flags.c:20:16: warning: calling function 'req_neg' requires negative capability '!gmu'
thread-safety-flags.c:18:6: note: thread warning in function 'test_negative_call_missing'
thread-safety-flags.c:33:10: warning: writing variable 'val' requires holding mutex 'b->mu' exclusively
thread-safety-flags.c:33:10: note: found near match 'a->mu'
thread-safety-flags.c:4:13: note: guarded_by declared here
thread-safety-flags.c:30:6: note: thread warning in function 'test_precise_and_verbose'
thread-safety-flags.c:50:9: warning: writing variable 'rep_x' requires holding mutex 'gmu' exclusively
thread-safety-flags.c:39:5: note: guarded_by declared here
thread-safety-flags.c:48:6: note: thread warning in function 'test_redecl_dedup'
thread-safety-flags.c:51:16: warning: calling function 'rep_req' requires holding mutex 'gmu' exclusively
thread-safety-flags.c:48:6: note: thread warning in function 'test_redecl_dedup'
thread-safety-flags.c:53:17: warning: releasing mutex 'gmu' that was not held
thread-safety-flags.c:53:17: note: mutex released here
thread-safety-flags.c:48:6: note: thread warning in function 'test_redecl_dedup'
thread-safety-flags.c:63:17: warning: writing variable 'rep_x' requires holding mutex 'gmu' exclusively
thread-safety-flags.c:39:5: note: guarded_by declared here
thread-safety-flags.c:58:6: note: thread warning in function 'test_runtime_bcp'
 * check-error-end
 */
