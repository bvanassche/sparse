/* 1. Preprocessor warnings obey active diagnostic pragma state */
#define PP_REDEF 1
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#define PP_REDEF 2
#if UNDEF_SUPPRESSED
#endif
#pragma clang diagnostic pop
#if UNDEF_VISIBLE
#endif

/* 2. Redefining _Pragma warns, honors macro body, and #undef restores builtin */
#define _Pragma(x)
_Pragma(123)
#undef _Pragma

/* 3. _Pragma edge cases: empty, #if 0, Clang-style post-expansion handling, comment between strings */
_Pragma("")
#if 0
_Pragma("GCC diagnostic error \"-Wdecl\"")
#endif
#define STR1(x) #x
#define STR2(x) STR1(x)
#define CAT1(a, b) a ## b
#define CAT2(a, b) CAT1(a, b)
static const char s_prescan[] = STR2(_Pragma("") hello);
static int CAT2(_Pragma("") prescan_, var) = 1;
#pragma GCC diagnostic push
_Pragma("GCC diagnostic ignored \"-Wde\"/*c*/\"cl\"")
int decl_suppressed_by_comment_concat(void) { return prescan_var + s_prescan[0]; }
#pragma GCC diagnostic pop

/* 4. Thread-safety sub-flags alone do not enable analysis without -Wthread-safety */
struct __attribute__((capability("mutex"))) M { int x; };
static struct M g_m1, g_m2;
static void m_lock(struct M *p) __attribute__((acquire_capability(p)));
static void m_unlock(struct M *p) __attribute__((release_capability(p)));
struct S { int v __attribute__((guarded_by(g_m1))); };
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wthread-safety-negative"
#pragma clang diagnostic warning "-Wthread-safety-precise"
#pragma clang diagnostic warning "-Wthread-safety-pointer"
static void ts_subflags_only(struct S *s)
{
	int *p = &s->v;
	(void)p;
	m_lock(&g_m2);
	s->v = 1;
	m_unlock(&g_m2);
}
#pragma clang diagnostic pop

/* 5. -Wno-context on CLI + pragma-enabled -Wcontext on a single return edge */
static void ctx_lock(void) __attribute__((context(c_lock, 0, 1)));
static int ctx_single_edge(int c)
{
	ctx_lock();
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	}
	return 0;
}

static int ctx_switch_mixed(int c)
{
	ctx_lock();
	switch (c) {
	case 1:
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	case 2:
		return 2;
	default:
		return 0;
	}
}

/*
 * check-name: pragma diagnostic review regressions 2
 * check-command: sparse -std=c11 -Wundef -Wno-context $file
 *
 * check-error-start
pragma-diagnostic-review-regress2.c:9:5: warning: undefined preprocessor identifier 'UNDEF_VISIBLE'
pragma-diagnostic-review-regress2.c:13:9: warning: redefining builtin macro '_Pragma'
pragma-diagnostic-review-regress2.c:55:12: warning: context imbalance in 'ctx_single_edge' - wrong count at exit
pragma-diagnostic-review-regress2.c:67:12: warning: context imbalance in 'ctx_switch_mixed' - wrong count at exit
 * check-error-end
 */
