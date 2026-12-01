struct __attribute__((capability("mutex"))) Mutex { int x; };
struct S {
	struct Mutex mu;
	int val __attribute__((guarded_by(mu)));
};

void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));

void test_near_match_suppressed(struct S *a, struct S *b)
{
	lock(&a->mu);
	b->val = 1;
	unlock(&a->mu);
}

void test_unheld_still_warns(struct S *b)
{
	b->val = 1;
}

/*
 * check-name: thread-safety -Wno-thread-safety-precise
 * check-command: sparse -Wno-decl -Wthread-safety -Wno-thread-safety-precise $file
 *
 * check-error-start
thread-safety-precise-off.c:19:10: warning: writing variable 'val' requires holding mutex 'b->mu' exclusively
 * check-error-end
 */
