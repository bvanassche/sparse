/*
 * Unreferenced block-scope typedef and extern declarations whose function
 * parameters wrap deferred typeof inside SYM_ARRAY must stay silent inside
 * dead if (0) branches and dead-only static inline functions while still
 * warning in live code.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise bw_t;

static inline void inl_dead_arr(void)
{
	typedef void (*td_dead)(typeof((bw_t)1) a[1]);
	extern void ext_dead(typeof((bw_t)2) a[1]);
}

static inline void inl_live_arr(void)
{
	typedef void (*td_live)(typeof((bw_t)3) a[1]);
}

void test_wrapped_array_params(void)
{
	if (0) {
		typedef void (*td2)(typeof((bw_t)4) a[1]);
		extern void ext2(typeof((bw_t)5) a[1]);
		inl_dead_arr();
	}
	typedef void (*td_ok)(typeof((bw_t)6) a[1]);
	extern void ext_ok(typeof((bw_t)7) a[1]);
	inl_live_arr();
}

/*
 * check-name: typeof-dead-block-array-param
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
typeof-dead-block-array-param.c:28:39: warning: cast to restricted bw_t
typeof-dead-block-array-param.c:29:36: warning: cast to restricted bw_t
typeof-dead-block-array-param.c:18:41: warning: cast to restricted bw_t
 * check-error-end
 */
