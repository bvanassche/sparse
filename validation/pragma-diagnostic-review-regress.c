/* 1. #include inside _Pragma(...) (repeated inclusion must not be skipped) */
static int outer_x;
#pragma GCC diagnostic push
_Pragma(
#include "pragma-include-arg.h"
)
static int test_pragma_include(void)
{
	int outer_x = 1;
	return outer_x;
}
#pragma GCC diagnostic pop

#pragma GCC diagnostic push
_Pragma(
#include "pragma-include-arg.h"
)
static int test_pragma_include_again(void)
{
	int outer_x = 2;
	return outer_x;
}
#pragma GCC diagnostic pop

/* 2. #pragma GCC diagnostic ignored suppresses depth_exceeded */
#define NEST1(x) if (c) { x }
#define NEST4(x) NEST1(NEST1(NEST1(NEST1(x))))
#define NEST16(x) NEST4(NEST4(NEST4(NEST4(x))))
#define NEST64(x) NEST16(NEST16(NEST16(NEST16(x))))
#define NEST256(x) NEST64(NEST64(NEST64(NEST64(x))))
#define NEST512(x) NEST256(NEST256(x))

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wthread-safety"
static void deep_suppressed(int c)
{
	NEST512(NEST512(c++;))
}
#pragma GCC diagnostic pop

/* 3. -Wcontext multi-return with one ignored branch and one imbalanced branch */
static void lock_ctx(void) __attribute__((context(ctx_lock, 0, 1)));
static void unlock_ctx(void) __attribute__((context(ctx_lock, 1, 0)));

static int mixed_ctx_returns(int c)
{
	lock_ctx();
	if (c) {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcontext"
		return 1;
#pragma GCC diagnostic pop
	}
	return 0;
}

/* 4. #pragma GCC diagnostic error "-Wcontext" upgrades to error */
#pragma GCC diagnostic push
#pragma GCC diagnostic error "-Wcontext"
static void err_ctx(void)
{
	unlock_ctx();
}
#pragma GCC diagnostic pop

/* 5. Raw 4-byte UTF-8 character in UTF-16 string literal (surrogate pair) */
_Static_assert(sizeof(u"😀") == 6, "UTF-16 surrogate pair + NUL");

/*
 * check-name: pragma diagnostic review regressions
 * check-command: sparse -std=c11 -Wno-decl -Wshadow -Wcontext -Wthread-safety $file
 *
 * check-error-start
pragma-diagnostic-review-regress.c:45:12: warning: context imbalance in 'mixed_ctx_returns' - wrong count at exit
pragma-diagnostic-review-regress.c:60:13: error: context imbalance in 'err_ctx' - unexpected unlock
 * check-error-end
 */
