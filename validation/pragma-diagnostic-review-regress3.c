/* 1. Unused static inline VLA bound must not evaluate unmuted under pragma */
static inline int unused_inline_vla(void)
{
	int b[undefined_ident_in_unused_inline];
	return (int)sizeof(b);
}

/* 2. Pragma inside EXPR_OFFSETOF and SYM_TYPEOF of unevaluated static inline */
struct __attribute__((capability("mutex"))) pm {
	int x;
};
static struct pm g_pm;
static int g_data __attribute__((guarded_by(g_pm)));
struct off_s {
	int arr[4];
};

static inline unsigned long inline_offsetof_pragma(void)
{
	return __builtin_offsetof(struct off_s, arr[
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety"
		g_data
#pragma clang diagnostic pop
	]);
}

static inline int inline_typeof_pragma(void)
{
	typeof(*(int (*)[
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety"
		g_data + 1
#pragma clang diagnostic pop
	])0) *p = (void *)0;
	return (int)sizeof(*p);
}

/* 3. Caller -Wcontext pragma propagates to internal merge BB of inlined fn */
static void ctx_lock(void) __attribute__((context(cl, 0, 1)));
static void ctx_unlock(void) __attribute__((context(cl, 1, 0)));
extern void ctx_side(void);

static inline void ctx_helper(int c)
{
	if (c)
		ctx_lock();
	ctx_side();
	if (!c)
		ctx_lock();
	ctx_unlock();
}

static void ctx_caller_error(int c)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wcontext"
	ctx_helper(c);
#pragma GCC diagnostic pop
}

static void ctx_caller_warning(int c)
{
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
	ctx_helper(c);
#pragma GCC diagnostic pop
}

/* 4. Branch-order symmetry between warning and error on trylock context exit */
static int ctx_try_warn_first(int a, int b) __attribute__((context(cl, 0, -1)))
{
	if (a) {
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
		return b;
#pragma GCC diagnostic pop
	}
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wcontext"
	return b;
#pragma GCC diagnostic pop
}

static int ctx_try_err_first(int a, int b) __attribute__((context(cl, 0, -1)))
{
	if (a) {
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wcontext"
		return b;
#pragma GCC diagnostic pop
	}
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
	return b;
#pragma GCC diagnostic pop
}

/* 5. Bare #undef _Pragma emits a warning */
#undef _Pragma

/* 6. UTF-16/UTF-32 capability() warns without disabling subsequent analysis */
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety-attributes"
struct __attribute__((capability(u"mutex"))) bad_u16 {
	int x;
};
struct __attribute__((capability(U"mutex"))) bad_u32 {
	int x;
};
#pragma clang diagnostic pop
void need_pm(void) __attribute__((requires_capability(g_pm)));
static void after_utf_cap(void)
{
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety"
	need_pm();
#pragma clang diagnostic pop
}

/*
 * check-name: pragma-diagnostic-review-regress3
 * check-command: sparse -std=c23 -Wno-decl -Wno-context $file
 *
 * check-error-start
pragma-diagnostic-review-regress3.c:100:2: warning: undefining builtin macro '_Pragma'
pragma-diagnostic-review-regress3.c:105:23: warning: invalid string literal encoding in 'capability' attribute
pragma-diagnostic-review-regress3.c:108:23: warning: invalid string literal encoding in 'capability' attribute
pragma-diagnostic-review-regress3.c:117:16: warning: calling function 'need_pm' requires holding mutex 'g_pm' exclusively
pragma-diagnostic-review-regress3.c:23:17: warning: reading variable 'g_data' requires holding mutex 'g_pm'
pragma-diagnostic-review-regress3.c:33:17: warning: reading variable 'g_data' requires holding mutex 'g_pm'
pragma-diagnostic-review-regress3.c:51:9: error: context imbalance in 'ctx_caller_error' - different lock contexts for basic block
pragma-diagnostic-review-regress3.c:51:9: warning: context imbalance in 'ctx_caller_warning' - different lock contexts for basic block
pragma-diagnostic-review-regress3.c:81:9: error: context imbalance in 'ctx_try_warn_first' - wrong count at exit
pragma-diagnostic-review-regress3.c:90:17: error: context imbalance in 'ctx_try_err_first' - wrong count at exit
 * check-error-end
 */
