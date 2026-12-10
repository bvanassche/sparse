/*
 * A declaration through typeof() of a function, e.g. 'typeof(f) g;',
 * declares a function like 'int g(void);' does, also without 'inline'.
 * Hence it is not allowed in a for-loop initializer.
 */
static inline int f(void)
{
	return 0;
}

int k(void);

void use_explicit(void)
{
	for (int g1(void); 0; )
		;
}

void use_typeof_inline_fn(void)
{
	for (typeof(f) g2; 0; )
		;
}

void use_typeof_fn(void)
{
	for (typeof(k) g3; 0; )
		;
}

void use_typeof_paren_fn(void)
{
	for (typeof((k)) g4; 0; )
		;
}

static int (*fp_deref)(void);

void use_typeof_ptr_deref_fn(void)
{
	for (typeof(*fp_deref) g5; 0; )
		;
}

/*
 * check-name: typeof-fn-decl-extern
 * check-command: sparse -Wno-decl $file
 *
 * check-error-start
typeof-fn-decl-extern.c:15:18: error: non-local var 'g1' in for-loop initializer
typeof-fn-decl-extern.c:21:24: error: non-local var 'g2' in for-loop initializer
typeof-fn-decl-extern.c:27:24: error: non-local var 'g3' in for-loop initializer
typeof-fn-decl-extern.c:33:26: error: non-local var 'g4' in for-loop initializer
typeof-fn-decl-extern.c:41:32: error: non-local var 'g5' in for-loop initializer
 * check-error-end
 */
