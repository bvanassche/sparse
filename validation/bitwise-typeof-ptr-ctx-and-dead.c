/*
 * Examining SYM_RESTRICT wrapping deferred typeof under pointers during
 * evaluation catches context-dependent and inline invalid modifiers.
 */
#define __bitwise __attribute__((bitwise))

static inline void inl_bad(double d)
{
	(void)sizeof(typeof(d) __bitwise *);
}

void test_ptr_ctx_err(double d)
{
	inl_bad(d);
	(void)sizeof(typeof(({ 1.0; })) __bitwise *);
}

/*
 * check-name: bitwise-typeof-ptr-ctx-and-dead
 * check-command: sparse -std=gnu23 -Wbitwise -Wno-decl $file
 *
 * check-error-start
bitwise-typeof-ptr-ctx-and-dead.c:15:51: error: invalid modifier
bitwise-typeof-ptr-ctx-and-dead.c:9:42: error: invalid modifier
 * check-error-end
 */
