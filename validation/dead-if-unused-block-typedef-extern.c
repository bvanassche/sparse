/*
 * Unreferenced block-scope typedef and extern declarations with deferred
 * typeof function parameters or bitwise wrappers inside dead if (0)
 * branches or dead-only static inline functions must stay silent, while
 * live block-scope declarations and live inline calls must still warn.
 */
#define __bitwise __attribute__((bitwise))
typedef unsigned int __bitwise bw_t;

struct B {
	int bf : 3;
};
extern struct B gb;

static inline void inl_dead_only(void)
{
	typedef void (*td_dead_inl)(typeof((bw_t)1) x);
	extern void ext_dead_inl(typeof((bw_t)2) x);
	typedef typeof(gb.bf) __bitwise r_dead_inl;
}

static inline void inl_live(void)
{
	typedef void (*td_live_inl)(typeof((bw_t)3) x);
}

void test_dead_and_live(void)
{
	if (0) {
		typedef void (*dead_td_fn)(typeof((bw_t)4) x);
		extern void dead_ext_fn(typeof((bw_t)5) x);
		typedef void (*dead_td_nested)(void (*cb)(typeof((bw_t)6) x));
		typedef typeof(gb.bf) __bitwise dead_td_r;
		extern typeof(gb.bf) __bitwise *dead_ext_rptr;
		inl_dead_only();
	}
	typedef void (*live_td_fn)(typeof((bw_t)7) x);
	extern void live_ext_fn(typeof((bw_t)8) x);
	inl_live();
}

/*
 * check-name: dead-if-unused-block-typedef-extern
 * check-command: sparse -m64 -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
dead-if-unused-block-typedef-extern.c:37:44: warning: cast to restricted bw_t
dead-if-unused-block-typedef-extern.c:38:41: warning: cast to restricted bw_t
dead-if-unused-block-typedef-extern.c:24:45: warning: cast to restricted bw_t
 * check-error-end
 */
