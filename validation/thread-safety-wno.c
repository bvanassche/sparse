/* E7: -Wno-thread-safety must disable -Wthread-safety-pointer/-negative/-beta */
struct __attribute__((capability("mutex"))) Mutex { int x; };
struct Mutex mu1;
int g_a __attribute__((guarded_by(mu1)));
void lock(struct Mutex *m) __attribute__((acquire_capability(m)));
void unlock(struct Mutex *m) __attribute__((release_capability(m)));

void test_disabled_all(void)
{
	g_a = 1;
	lock(&mu1);
	unlock(&mu1);
}

int *test_disabled_ptr(void)
{
	return &g_a;
}

int test_disabled_try(void) __attribute__((try_acquire_capability(1, mu1)))
{
	return 1;
}

/*
 * check-name: -Wno-thread-safety disables all thread-safety sub-warnings
 * check-command: sparse -Wno-decl -Wthread-safety -Wthread-safety-pointer -Wthread-safety-negative -Wthread-safety-beta -Wthread-safety-verbose -Wno-thread-safety $file
 */
