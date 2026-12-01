/* C7: Evaluation error in uncalled static inline is not reported and must not poison has_error for TU */
struct __attribute__((capability("mutex"))) Mutex { int x; };
struct Mutex mu1;
int g_a __attribute__((guarded_by(mu1)));

static inline void broken_uncalled(void)
{
	undeclared_x = 1;
}

static inline void tsa_inline_bug(void)
{
	g_a = 1;
}

void tsa_normal_bug(void)
{
	g_a = 2;
}

/*
 * check-name: thread-safety uncalled inline error does not silence TU
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-inline-error.c:18:9: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
thread-safety-inline-error.c:13:9: warning: writing variable 'g_a' requires holding mutex 'mu1' exclusively
 * check-error-end
 */
