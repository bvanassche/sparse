struct __attribute__((capability("mutex"))) Mutex { int x; };
extern struct Mutex mu;
struct Mutex *get_mu_v(int tag, ...);

enum { NEG1 = -1 };
enum { NEG1_64 = -1LL, BIG = 1LL << 40 };

/* same_cap_arg: width and signedness comparison via ts_eval_ice() */
int f_redecl_32(void) __attribute__((try_acquire_capability(1, get_mu_v(0, NEG1))));
int f_redecl_32(void) __attribute__((try_acquire_capability(1, get_mu_v(0, 0xffffffffU))));

int f_samedecl_32(void)
	__attribute__((try_acquire_capability(1, get_mu_v(0, NEG1))))
	__attribute__((try_acquire_shared_capability(1, get_mu_v(0, 0xffffffffU))));

int f_redecl_64(void) __attribute__((try_acquire_capability(1, get_mu_v(0, NEG1_64))));
int f_redecl_64(void) __attribute__((try_acquire_capability(1, get_mu_v(0, 0xffffffffffffffffULL))));

int f_samedecl_64(void)
	__attribute__((try_acquire_capability(1, get_mu_v(0, NEG1_64))))
	__attribute__((try_acquire_shared_capability(1, get_mu_v(0, 0xffffffffffffffffULL))));

int f_same_neg1(void) __attribute__((try_acquire_capability(1, get_mu_v(0, NEG1))));
int f_same_neg1(void) __attribute__((try_acquire_capability(1, get_mu_v(0, NEG1_64))));

int f_neg1_vs_lit(void) __attribute__((try_acquire_capability(1, get_mu_v(0, NEG1))));
int f_neg1_vs_lit(void) __attribute__((try_acquire_capability(1, get_mu_v(0, -1))));

/* have_common_success_value: respect return type domain */
unsigned int try_u_disjoint(void)
	__attribute__((try_acquire_capability(1, mu)))
	__attribute__((try_acquire_shared_capability_range(-5, 0, mu)));

unsigned int try_u_overlap(void)
	__attribute__((try_acquire_capability(1, mu)))
	__attribute__((try_acquire_shared_capability_range(1, 5, mu)));

int try_s_overlap(void)
	__attribute__((try_acquire_capability(1, mu)))
	__attribute__((try_acquire_shared_capability_range(-5, 0, mu)));

/* Empty tagged nested record declaration emits ignored warning, not error */
struct OuterEmpty {
	__attribute__((capability("mutex"))) struct InnerEmpty { int x; };
	__attribute__((capability("mutex"))) union InnerEmptyU { int y; };
};

/*
 * check-name: thread-safety-attr-review-regress2
 * check-command: sparse -std=c11 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-attr-review-regress2.c:10:38: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attr-review-regress2.c:9:38: note: previous attribute is here
thread-safety-attr-review-regress2.c:17:38: warning: 'try_acquire_capability' attribute on redeclaration conflicts with previous declaration; ignoring the attribute
thread-safety-attr-review-regress2.c:16:38: note: previous attribute is here
thread-safety-attr-review-regress2.c:36:24: warning: 'try_acquire_shared_capability_range' attribute conflicts with previous attribute; ignoring the attribute
thread-safety-attr-review-regress2.c:35:24: note: previous attribute is here
thread-safety-attr-review-regress2.c:40:24: warning: 'try_acquire_shared_capability_range' attribute conflicts with previous attribute; ignoring the attribute
thread-safety-attr-review-regress2.c:39:24: note: previous attribute is here
thread-safety-attr-review-regress2.c:44:24: warning: attribute 'capability' is ignored, place it after "struct" to apply attribute to type declaration
thread-safety-attr-review-regress2.c:45:24: warning: attribute 'capability' is ignored, place it after "union" to apply attribute to type declaration
 * check-error-end
 */
