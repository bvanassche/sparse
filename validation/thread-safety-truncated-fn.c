/*
 * Verify thread-safety analysis is skipped on a truncated function body
 * that hits early EOF without a closing '}'.
 */
struct __attribute__((capability("mutex"))) Mutex { int x; };
static struct Mutex m;
static int data __attribute__((guarded_by(m)));

static void lock(struct Mutex *mu) __attribute__((acquire_capability(mu)));

/*
 * check-name: thread-safety-truncated-fn
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-truncated-fn.c:24:0: error: Expected } at end of function
thread-safety-truncated-fn.c:24:0: error: got end-of-input
 * check-error-end
 */
static void truncated_fn(void)
{
	lock(&m);
	data = 1;
