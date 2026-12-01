static void unl(void) __attribute__((context(l, 1, 0)));
static void lck(void) __attribute__((context(l, 0, 1)));
extern int c;

/* An ignored unexpected unlock must not hide a later imbalance. */
static void leak_after_ignored_unlock(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	unl();
#pragma GCC diagnostic pop
	lck();
	lck();
	if (c)
		lck();
}

static void balanced_after_ignored_unlock(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	unl();
#pragma GCC diagnostic pop
	lck();
	unl();
}

static void ignored_unlock_only(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	unl();
#pragma GCC diagnostic pop
}

struct lock {
	int v;
};

static void ctx_unlock(struct lock *p) __attribute__((context(p, 1, 0)));
static void ctx_check(struct lock *p) __attribute__((context(p, -1, 1)));

typedef void (*unl_fn_t)(void) __attribute__((context(l, 1, 0)));
extern unl_fn_t unl_ptr;

#define CTX_UNSAFE(x)					\
	_Pragma("GCC diagnostic push")			\
	_Pragma("GCC diagnostic ignored \"-Wcontext\"")	\
	(x)						\
	_Pragma("GCC diagnostic pop")

static inline struct lock *get_lock_inline(struct lock *p)
{
	return p;
}

static inline unl_fn_t get_unlock_fn_inline(void)
{
	return unl_ptr;
}

/* Pragma inside call argument must not suppress OP_CONTEXT at call site. */
static void arg_pragma_does_not_suppress_unlock(struct lock *p)
{
	ctx_unlock(CTX_UNSAFE(p));
}

static void arg_pragma_does_not_suppress_check(struct lock *p)
{
	ctx_check(CTX_UNSAFE(p));
}

/* Pragma inside indirect callee must not suppress OP_CONTEXT at call site. */
static void callee_pragma_does_not_suppress_unlock(void)
{
	CTX_UNSAFE(unl_ptr)();
}

/* Inline helper position must not leak out and break ignored call site. */
static void ignored_unlock_with_inline_arg(struct lock *p)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_unlock(get_lock_inline(p));
#pragma GCC diagnostic pop
}

static void ignored_check_with_inline_arg(struct lock *p)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	ctx_check(get_lock_inline(p));
#pragma GCC diagnostic pop
}

static void ignored_indirect_unlock_with_inline_callee(void)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
	get_unlock_fn_inline()();
#pragma GCC diagnostic pop
}

/*
 * check-name: pragma-diagnostic-context-unlock
 * check-command: sparse $file
 *
 * check-error-start
pragma-diagnostic-context-unlock.c:14:9: warning: context imbalance in 'leak_after_ignored_unlock' - wrong count at exit
pragma-diagnostic-context-unlock.c:63:13: warning: context imbalance in 'arg_pragma_does_not_suppress_unlock' - unexpected unlock
pragma-diagnostic-context-unlock.c:70:18: warning: context check failure
pragma-diagnostic-context-unlock.c:74:13: warning: context imbalance in 'callee_pragma_does_not_suppress_unlock' - unexpected unlock
 * check-error-end
 */
