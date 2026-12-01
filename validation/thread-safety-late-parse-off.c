#define REQUIRES(...) __attribute__((requires_capability(__VA_ARGS__)))
#define GUARDED_BY(x) __attribute__((guarded_by(x)))

struct __attribute__((capability("mutex"))) Mutex { int x; };

struct ForwardStruct {
	int data GUARDED_BY(mu);
	struct Mutex mu;
};

void req_early_param(void (*cb)(void) REQUIRES(m), struct Mutex *m);

/*
 * check-name: thread-safety early attribute parsing (without late-parse flag)
 * check-command: sparse -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-late-parse-off.c:7:18: error: undefined identifier 'mu'
thread-safety-late-parse-off.c:11:39: error: undefined identifier 'm'
 * check-error-end
 */
