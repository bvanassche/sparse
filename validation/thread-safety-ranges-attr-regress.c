typedef struct __attribute__((capability("mutex"))) mutex {
	int x;
} mutex_t;

extern mutex_t mu;
extern int rt_x;
extern int side_fn(void);

/* Nested __builtin_constant_p() in strict ICE attribute context */
int b1(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p(__builtin_constant_p(rt_x)), 1, mu)));
int b2(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p((void *)(__builtin_constant_p(rt_x) ? 0 : 0)), 1, mu)));
int b3(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p(1 + __builtin_constant_p(rt_x)), 1, mu)));
int b4(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p(1 / __builtin_constant_p(rt_x)), 0, mu)));

/* Pure-constant comma, float, and string indexing in __builtin_constant_p() */
int b5(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p((1, 2)), 1, mu)));
int b6(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p(((void)0, 2)), 1, mu)));
int b7(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p((side_fn(), 2)), 0, mu)));
int b8(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p((int)(1.0 + 2.0)), 1, mu)));
int b9(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p(!(1.0 < 2.0)), 1, mu)));
int b10(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p((1.0 + 2.0) ? 1 : rt_x), 1, mu)));
int b11(void) __attribute__((try_acquire_capability_range(
	__builtin_constant_p("abc"[0] + 1), 1, mu)));

/* Depth-15 chained GNU Elvis expression (previously blew 4096-step budget) */
#define E1 (1 ?: 0)
#define E2 (E1 ?: 0)
#define E3 (E2 ?: 0)
#define E4 (E3 ?: 0)
#define E5 (E4 ?: 0)
#define E6 (E5 ?: 0)
#define E7 (E6 ?: 0)
#define E8 (E7 ?: 0)
#define E9 (E8 ?: 0)
#define E10 (E9 ?: 0)
#define E11 (E10 ?: 0)
#define E12 (E11 ?: 0)
#define E13 (E12 ?: 0)
#define E14 (E13 ?: 0)
#define E15 (E14 ?: 0)
int elvis_deep(void) __attribute__((try_acquire_capability(E15, mu)));

/* C23 constexpr float named constants with non-literal constant initializers */
static constexpr double cd_bin = 1.0 + 2.0;
static constexpr double cd_int = 1;
static constexpr double cd_cast = (double)1.5f;
static constexpr double cd_cond = 1 ? 1.5 : 2.5;
int f_cd_bin(void) __attribute__((try_acquire_capability((int)cd_bin, mu)));
int f_cd_int(void) __attribute__((try_acquire_capability((int)cd_int, mu)));
int f_cd_cast(void) __attribute__((try_acquire_capability((int)cd_cast, mu)));
int f_cd_cond(void) __attribute__((try_acquire_capability((int)cd_cond, mu)));

/*
 * check-name: thread-safety-ranges-attr-regress
 * check-command: sparse -std=c23 -Wno-decl -Wthread-safety $file
 *
 * check-error-start
thread-safety-ranges-attr-regress.c:58:35: warning: 'try_acquire_capability' attribute success value 3 is treated as 'true'
 * check-error-end
 */
