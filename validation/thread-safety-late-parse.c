#define REQUIRES(...) __attribute__((requires_capability(__VA_ARGS__)))
#define ACQUIRE(...) __attribute__((acquire_capability(__VA_ARGS__)))
#define RELEASE(...) __attribute__((release_capability(__VA_ARGS__)))
#define GUARDED_BY(x) __attribute__((guarded_by(x)))
#define PT_GUARDED_BY(x) __attribute__((pt_guarded_by(x)))
#define ACQUIRED_BEFORE(x) __attribute__((acquired_before(x)))
#define ACQUIRED_AFTER(x) __attribute__((acquired_after(x)))

struct __attribute__((capability("mutex"))) Mutex { int x; };

struct ForwardStruct {
	int data GUARDED_BY(mu);
	int *ptr PT_GUARDED_BY(mu);
	struct Mutex m1 ACQUIRED_BEFORE(m2);
	struct Mutex m2 ACQUIRED_AFTER(mu);
	struct Mutex mu;
	void (*op)(struct ForwardStruct *self) REQUIRES(self->mu);
};

void lock_fn(int dummy, struct Mutex *m) ACQUIRE(m);
void unlock_fn(int dummy, struct Mutex *m) RELEASE(m);
void req_late_param(void (*cb)(void) REQUIRES(m), struct Mutex *m);
void bad_unknown(void (*cb)(void) REQUIRES(unknown_p));

void lock_m(struct Mutex *m) ACQUIRE(m);
void unlock_m(struct Mutex *m) RELEASE(m);

void test_forward(struct ForwardStruct *s)
{
	s->data = 1;
	*s->ptr = 2;
	lock_m(&s->mu);
	s->data = 3;
	*s->ptr = 4;
	unlock_m(&s->mu);
}

/*
 * check-name: thread-safety late attribute parsing
 * check-command: sparse -Wno-decl -Wthread-safety -fexperimental-late-parse-attributes $file
 *
 * check-error-start
thread-safety-late-parse.c:23:35: error: undefined identifier 'unknown_p'
thread-safety-late-parse.c:30:10: warning: writing variable 'data' requires holding mutex 's->mu' exclusively
thread-safety-late-parse.c:31:11: warning: writing the value pointed to by 'ptr' requires holding mutex 's->mu' exclusively
 * check-error-end
 */
