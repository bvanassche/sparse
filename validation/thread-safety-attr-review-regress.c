struct __attribute__((capability("mutex"))) mutex {
	int x;
};

struct holder {
	struct mutex mu;
};

extern struct mutex g_mu;
extern struct mutex g_arr[4];

/* void * capability typedef cast of 0 keeps ts_cap */
typedef void * __attribute__((capability("mutex"))) void_lock_t;
void void_cap_fn(void) __attribute__((requires_capability((void_lock_t)0)));

/* Trailing reentrant_capability after forward-declared capability */
struct __attribute__((capability("mutex"))) fwd_reent;
struct fwd_reent { int x; } __attribute__((reentrant_capability));

/* same_cap_arg(): arrow vs (*p).mu, unfolded ICE subscript, EXPR_COMMA */
int same_member(struct holder *p) __attribute__((try_acquire_capability(1, p->mu)));
int same_member(struct holder *q) __attribute__((try_acquire_capability(1, (*q).mu)));

int same_sub(void) __attribute__((try_acquire_capability(1, g_arr[1 + 1])));
int same_sub(void) __attribute__((try_acquire_capability(1, g_arr[2])));

int same_comma(struct mutex *m) __attribute__((try_acquire_capability(1, (0, m))));
int same_comma(struct mutex *m) __attribute__((try_acquire_capability(1, (0, m))));

/* C23 [[clang::...]] inside parenthesized declarator is rejected */
void ([[clang::requires_capability(g_mu)]] *bad_fp)(void);

/* acquired_before(undef) on non-capability global does not poison TU */
int not_a_cap __attribute__((acquired_before(undef_before_sym)));
int still_checked_attr __attribute__((guarded_by(g_mu)));

/*
 * check-name: thread-safety-attr-review-regress
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-attr-review-regress.c:31:7: error: an attribute list cannot appear here
thread-safety-attr-review-regress.c:34:46: error: undefined identifier 'undef_before_sym'
 * check-error-end
 */
