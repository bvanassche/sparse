/*
 * test-dissect --param=dissect-show-all-symbols must resolve deferred nested
 * typeof/typeof_unqual typedefs before reporting them instead of printing
 * "unknown type 10"/"11".
 */
static inline int h(void)
{
	return 0;
}

typedef typeof(typeof(&h)) fn_t;
typedef typeof_unqual(typeof(&h)) fn_u_t;

/*
 * check-name: typeof-nested-dissect-typedef
 * check-command: test-dissect --param=dissect-show-all-symbols -std=gnu23 $file
 *
 * check-output-ignore
 * check-output-contains: def[[:space:]]*t fn_t[[:space:]]*int ( \\* )( \\.\\.\\. )
 * check-output-contains: def[[:space:]]*t fn_u_t[[:space:]]*int ( \\* )( \\.\\.\\. )
 * check-output-excludes: unknown type
 */
