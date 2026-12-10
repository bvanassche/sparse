/*
 * Under pre-C23 standards, a sole unnamed unqualified deferred typeof
 * parameter resolving to void must be accepted in function definitions, while
 * one resolving to a non-void type must still emit the C23 diagnostic.
 */
static inline void vf_inl(void)
{
}
static inline int if_inl(void)
{
	return 0;
}

typedef typeof(typeof(vf_inl())) my_void_t;
typedef typeof(typeof(if_inl())) my_int_t;
typedef typeof(const typeof(if_inl())) my_cint_t;

void ok_direct(typeof(typeof(vf_inl())))
{
	return;
}

void ok_typedef(my_void_t)
{
	return;
}

void bad_nonvoid_direct(typeof(typeof(if_inl())))
{
	return;
}

void bad_nonvoid_typedef(my_int_t)
{
	return;
}

void bad_const_typedef(my_cint_t)
{
	return;
}

void bad_const_direct(typeof(const typeof(if_inl())))
{
	return;
}

void bad_const_outer(const typeof(typeof(if_inl())))
{
	return;
}

void bad_const_void(typeof(const typeof(vf_inl())))
{
	return;
}

/*
 * check-name: typeof-nested-c11-void-param
 * check-command: sparse -std=gnu11 -Wno-decl $file
 *
 * check-error-start
typeof-nested-c11-void-param.c:48:22: error: omitting parameter name in function definition is a C23 feature
typeof-nested-c11-void-param.c:28:25: error: omitting parameter name in function definition is a C23 feature
typeof-nested-c11-void-param.c:33:26: error: omitting parameter name in function definition is a C23 feature
typeof-nested-c11-void-param.c:38:24: error: omitting parameter name in function definition is a C23 feature
typeof-nested-c11-void-param.c:43:23: error: omitting parameter name in function definition is a C23 feature
typeof-nested-c11-void-param.c:53:21: error: 'void' must be the only parameter
 * check-error-end
 */
