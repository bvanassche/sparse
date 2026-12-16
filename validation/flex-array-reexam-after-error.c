/*
 * Re-examining an array type with a pending suppressed warning while
 * has_error is set must defer the warning again rather than marking it
 * emitted while silenced and dropping it for later clean functions.
 */
struct flex {
	int n;
	int a[];
};

typedef struct flex arr_flex_t[2];

void dead_fn(void)
{
	if (0)
		(void)sizeof(arr_flex_t);
}

void bad_fn(void)
{
	(void)undef_err;
	(void)sizeof(arr_flex_t);
}

void clean_fn(void)
{
	(void)sizeof(arr_flex_t);
}

/*
 * check-name: flex-array-reexam-after-error
 * check-command: sparse -std=gnu23 -Wflexible-array-array -Wno-decl $file
 *
 * check-error-start
flex-array-reexam-after-error.c:21:15: error: undefined identifier 'undef_err'
flex-array-reexam-after-error.c:11:31: warning: array of flexible structures
 * check-error-end
 */
