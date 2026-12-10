/*
 * queue_deferred_typeof_checks() must not stop at depth 256 while
 * sym_contains_deferred_typeof_rec() keeps types with depth > 256 deferred;
 * otherwise inner SYM_RESTRICT nodes beyond 256 pointer indirections never
 * get validated.
 */
static inline double h_bad(void)
{
	return 1.0;
}

static inline int h_ok(void)
{
	return 0;
}

typedef typeof(h_bad()) __attribute__((bitwise))
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	bad_bw_260;

typedef typeof(h_ok()) __attribute__((bitwise))
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
	good_bw_260;

/*
 * check-name: typeof-deep-bitwise-over-256
 * check-command: sparse -std=gnu23 -Wno-decl $file
 *
 * check-error-start
typeof-deep-bitwise-over-256.c:18:9: error: invalid modifier
 * check-error-end
 */
