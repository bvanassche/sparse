/*
 * Regression test: _Bool range bounds on try_acquire_capability_range must be
 * rejected as an error (non-integer-constant bound).
 */
struct __attribute__((capability("mutex"))) Mutex {};
struct Mutex mu1;
int bad_bool_range(void) __attribute__((try_acquire_capability_range((_Bool)0, (_Bool)1, mu1)));

/*
 * check-name: thread-safety-regress-err
 * check-command: sparse -Wno-decl -Wthread-safety -Wsparse-error $file
 * check-exit-value: 1
 *
 * check-error-start
thread-safety-regress-err.c:7:41: error: 'try_acquire_capability_range' attribute requires parameter 1 to be an integer constant
 * check-error-end
 */
